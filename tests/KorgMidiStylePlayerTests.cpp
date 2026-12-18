#include "core/KorgMidiStylePlayer.hpp"
#include "midi/MidiFirewall.hpp"

#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>
#include <map>
#include <mutex>

#include <QFile>
#include <QString>

using namespace prosound::core;
using namespace prosound::midi;

int main() {
    // 1. Drum / Percussion nunca transp�em; Bass / Acc transp�em
    assert(KorgMidiStylePlayer::transposeNoteForTrack(36, true, 5) == 36);
    assert(KorgMidiStylePlayer::transposeNoteForTrack(42, true, 7) == 42);
    assert(KorgMidiStylePlayer::transposeNoteForTrack(48, false, 5) == 53);

    // 2. Clock dedicado dispara eventos e Stop aciona panicCb
    {
        KorgStyleDocument doc;
        doc.name = QStringLiteral("TestStyle");
        doc.tempoBpm = 120;
        doc.lengthTicks = kKorgPpqn * 4;

        KorgStyleTrackData drumTrack;
        drumTrack.midiChannel = 9;
        drumTrack.isDrumOrPerc = true;
        drumTrack.events.push_back({0, 0x90, 36, 100});

        KorgStyleTrackData bassTrack;
        bassTrack.midiChannel = 8;
        bassTrack.isDrumOrPerc = false;
        bassTrack.events.push_back({0, 0x90, 48, 90});

        doc.tracks.push_back(drumTrack);
        doc.tracks.push_back(bassTrack);

        int sentDrumNote = -1;
        int sentBassNote = -1;
        bool panicCalled = false;

        KorgMidiStylePlayer player(
            [&](int ch, std::uint8_t status, std::uint8_t d1, std::uint8_t, MappingTrustStatus) {
                if (status == 0x90 && ch == 9) sentDrumNote = d1;
                if (status == 0x90 && ch == 8) sentBassNote = d1;
            },
            [&]() { panicCalled = true; });

        player.setChordRootSemitones(5); // F (nao deve mais transpor no app)
        player.setDocument(doc, MappingTrustStatus::Verified);
        player.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        player.stop();

        assert(sentDrumNote == 36); // Bateria crua
        assert(sentBassNote == 48); // Opcao A: app NAO transpoe (teclado faz)
        assert(panicCalled);
    }

    // 3. Nota de ritmo NAO e bloqueada por trust (so SysEx e critico)
    {
        MidiFirewall fw;
        MidiCommandContext ctx;
        ctx.channel = 8;
        ctx.trustStatus = MappingTrustStatus::Draft;
        ctx.operationMode = OperationMode::LiveShow;
        assert(fw.canSend(ctx)); // nota/CC/PC sempre liberados
    }

    // 4. Bank/PC por trilha antes das notas (Ballada 1) + ACCOMP OFF = so Drums
    {
        KorgStyleBank bank;
        const QString fav1 =
            QStringLiteral("C:/Users/Robson/source/Prosound-wk/sf2/OriginalJan2025.SET/STYLE/FAVORITE01.STY");
        if (QFile::exists(fav1) && bank.loadFromFile(fav1)) {
            const auto doc = bank.parseStyleByIndex(0);
            int drumMsb = -1, drumLsb = -1, drumPc = -1, drumNotes = 0, bassNotes = 0;
            KorgMidiStylePlayer player(
                [&](int ch, std::uint8_t st, std::uint8_t d1, std::uint8_t d2, MappingTrustStatus) {
                    const int type = st & 0xF0;
                    if (ch == 9 && type == 0xB0 && d1 == 0) drumMsb = d2;
                    if (ch == 9 && type == 0xB0 && d1 == 32) drumLsb = d2;
                    if (ch == 9 && type == 0xC0) drumPc = d1;
                    if (ch == 9 && type == 0x90) ++drumNotes;
                    if (ch == 8 && type == 0x90) ++bassNotes;
                },
                []() {});
            player.setAccompEnabled(false); // OFF = so Drums
            player.setDocument(doc, MappingTrustStatus::Verified);
            player.start();
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
            player.stop();
            assert(drumMsb == 120 && drumLsb == 64 && drumPc == 96); // Drum 120/64/96
            assert(drumNotes > 0);
            assert(bassNotes == 0); // ACCOMP OFF silencia o Bass
        }
    }

    // 5. P2.2 - Troca de secao AO VIVO (Elementos/CVs): agenda na virada do
    //    compasso, Bank/PC do novo CV antes das notas, FILL volta pro VAR,
    //    ENDING toca ate o fim e para (panic), ACCOMP OFF = so Drums.
    {
        const int num = 1;                       // 1/4 -> ticksPerBar = 384
        const int len = kKorgPpqn * num;         // 1 compasso por secao

        auto makeTrack = [](int ch, int msb, int lsb, int pc, bool drum, std::uint8_t note) {
            KorgStyleTrackData t;
            t.midiChannel = ch;
            t.msb = msb;
            t.lsb = lsb;
            t.program = pc;
            t.isDrumOrPerc = drum;
            t.events.push_back({0, 0x90, note, 100});
            return t;
        };
        auto makeElem = [&](KorgStyleElementId id, QList<KorgStyleTrackData> tr) {
            KorgStyleElement e;
            e.id = id;
            e.hasData = true;
            e.numerator = num;
            e.denominator = 4;
            e.lengthTicks = len;
            e.cvWithDataMask = 1;
            KorgChordVariation cv;
            cv.available = true;
            cv.tracks = tr;
            cv.lengthTicks = len;
            e.cvs.append(cv);
            return e;
        };

        KorgStyleDocument doc;
        doc.name = QStringLiteral("P22");
        doc.tempoBpm = 300; // 0.2s por compasso
        doc.numerator = num;
        doc.lengthTicks = len;
        doc.elements.resize(15); // index == ordinal do enum

        // Drum (ch9) + Bass (ch8) por elemento; MSB/LSB/PC distintos por secao.
        doc.elements[static_cast<int>(KorgStyleElementId::Var1)] = makeElem(
            KorgStyleElementId::Var1,
            {makeTrack(9, 120, 64, 96, true, 36), makeTrack(8, 120, 64, 96, false, 48)});
        doc.elements[static_cast<int>(KorgStyleElementId::Var2)] = makeElem(
            KorgStyleElementId::Var2,
            {makeTrack(9, 122, 66, 98, true, 40), makeTrack(8, 122, 66, 98, false, 50)});
        doc.elements[static_cast<int>(KorgStyleElementId::Fill1)] = makeElem(
            KorgStyleElementId::Fill1,
            {makeTrack(9, 121, 65, 97, true, 38), makeTrack(8, 121, 65, 97, false, 49)});
        doc.elements[static_cast<int>(KorgStyleElementId::Ending1)] = makeElem(
            KorgStyleElementId::Ending1,
            {makeTrack(9, 123, 67, 99, true, 41), makeTrack(8, 123, 67, 99, false, 51)});

        auto enc = [](int msb, int lsb, int pc) { return msb * 10000 + lsb * 100 + pc; };
        std::vector<int> triples; // triplos Bank/PC observados no ch9
        int curMsb = -1, curLsb = -1;
        int drumNotes = 0, bassNotes = 0;
        bool panicCalled = false;

        KorgMidiStylePlayer player(
            [&](int ch, std::uint8_t st, std::uint8_t d1, std::uint8_t d2, MappingTrustStatus) {
                const int type = st & 0xF0;
                if (ch == 9) {
                    if (type == 0xB0 && d1 == 0) curMsb = d2;
                    else if (type == 0xB0 && d1 == 32) curLsb = d2;
                    else if (type == 0xC0 && curMsb >= 0 && curLsb >= 0)
                        triples.push_back(enc(curMsb, curLsb, d1));
                    else if (type == 0x90) ++drumNotes;
                } else if (ch == 8 && type == 0x90) {
                    ++bassNotes;
                }
            },
            [&]() { panicCalled = true; });

        player.setDocument(doc, MappingTrustStatus::Verified);
        player.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(60));

        // Pede VAR2 (nova variacao base) na virada.
        player.setActiveElement(KorgStyleElementId::Var2);
        std::this_thread::sleep_for(std::chrono::milliseconds(320));

        // Pede FILL1: entra na virada, toca e volta pro VAR ativo (agora VAR2).
        player.setActiveElement(KorgStyleElementId::Fill1);
        std::this_thread::sleep_for(std::chrono::milliseconds(520));

        // Pede ENDING1: toca ate o fim e para.
        player.setActiveElement(KorgStyleElementId::Ending1);
        std::this_thread::sleep_for(std::chrono::milliseconds(520));
        player.stop();

        auto count = [&](int code) {
            int n = 0;
            for (int v : triples) if (v == code) ++n;
            return n;
        };
        assert(count(enc(120, 64, 96)) == 1); // VAR1 apenas no start
        assert(count(enc(122, 66, 98)) >= 2); // VAR2: aplicado + retorno do FILL
        assert(count(enc(121, 65, 97)) >= 1); // FILL1 enviou Bank/PC
        assert(count(enc(123, 67, 99)) >= 1); // ENDING1 enviou Bank/PC
        assert(drumNotes > 0);
        assert(panicCalled); // ENDING terminou -> panic

        // ACCOMP OFF: so Drums (canal 9) em QUALQUER secao.
        int offDrum = 0, offBass = 0;
        KorgMidiStylePlayer offPlayer(
            [&](int ch, std::uint8_t st, std::uint8_t, std::uint8_t, MappingTrustStatus) {
                if ((st & 0xF0) != 0x90) return;
                if (ch == 9) ++offDrum;
                if (ch == 8) ++offBass;
            },
            []() {});
        offPlayer.setAccompEnabled(false);
        offPlayer.setDocument(doc, MappingTrustStatus::Verified);
        offPlayer.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        offPlayer.setActiveElement(KorgStyleElementId::Fill1);
        std::this_thread::sleep_for(std::chrono::milliseconds(520));
        offPlayer.stop();
        assert(offDrum > 0);
        assert(offBass == 0); // Bass silenciado mesmo apos trocar de secao
    }

    // 6. P2.3 - Disponibilidade real (Ballada 1): FILL 1..4 e ENDING presentes
    //    => botoes de secao habilitados (e um ritmo sem FILL desabilitaria).
    {
        KorgStyleBank bank;
        const QString fav1 =
            QStringLiteral("C:/Users/Robson/source/Prosound-wk/sf2/OriginalJan2025.SET/STYLE/FAVORITE01.STY");
        if (QFile::exists(fav1) && bank.loadFromFile(fav1)) {
            const auto doc = bank.parseStyleByIndex(0);
            auto hasData = [&](KorgStyleElementId id) {
                const int i = static_cast<int>(id);
                if (i >= doc.elements.size()) return false;
                for (const auto& cv : doc.elements[i].cvs)
                    if (cv.available) return true;
                return false;
            };
            assert(hasData(KorgStyleElementId::Var1));
            assert(hasData(KorgStyleElementId::Fill1));
            assert(hasData(KorgStyleElementId::Fill2));
            assert(hasData(KorgStyleElementId::Fill3));
            assert(hasData(KorgStyleElementId::Fill4));
            assert(hasData(KorgStyleElementId::Ending1));
            assert(hasData(KorgStyleElementId::Intro1));
        }
    }

    // 7. P2.3 - BPM 0 no arquivo: clock interno 120 p/ o scheduler andar.
    {
        KorgStyleDocument doc;
        doc.name = QStringLiteral("BPM0");
        doc.tempoBpm = 0; // Ballada 1
        doc.numerator = 1;
        doc.lengthTicks = kKorgPpqn;
        KorgStyleTrackData drum;
        drum.midiChannel = 9;
        drum.isDrumOrPerc = true;
        drum.events.push_back({0, 0x90, 36, 100});
        drum.events.push_back({100, 0x90, 38, 100});
        drum.events.push_back({200, 0x90, 40, 100});
        doc.tracks.push_back(drum);

        int notes = 0;
        KorgMidiStylePlayer p(
            [&](int, int st, std::uint8_t, std::uint8_t, MappingTrustStatus) {
                if ((st & 0xF0) == 0x90) ++notes;
            },
            []() {});
        p.setDocument(doc, MappingTrustStatus::Verified);
        assert(p.bpm() == 120); // fallback interno (nao mostra no display)
        p.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(400));
        p.stop();
        assert(notes >= 3); // ticks 0/100/200 (>0: relogio andou com 120 interno)
        p.setBpm(240);
        assert(p.bpm() == 240); // spinbox do cabecalho obedece
        p.setBpm(0);
        assert(p.bpm() == 30); // clamp do setBpm
    }

    // 8. P2.3 - Troca IMEDIATA (parado) e AUTO FILL (tocando: FILL -> MAIN).
    {
        auto mkTrack = [](int ch, int msb, int lsb, int pc, bool drum, std::uint8_t note) {
            KorgStyleTrackData t;
            t.midiChannel = ch;
            t.msb = msb;
            t.lsb = lsb;
            t.program = pc;
            t.isDrumOrPerc = drum;
            t.events.push_back({0, 0x90, note, 100});
            return t;
        };
        auto mkElem = [](KorgStyleElementId id, QList<KorgStyleTrackData> tr) {
            KorgStyleElement e;
            e.id = id;
            e.hasData = true;
            e.numerator = 1;
            e.denominator = 4;
            e.lengthTicks = kKorgPpqn;
            e.cvWithDataMask = 1;
            KorgChordVariation cv;
            cv.available = true;
            cv.tracks = tr;
            cv.lengthTicks = kKorgPpqn;
            e.cvs.append(cv);
            return e;
        };
        KorgStyleDocument doc;
        doc.name = QStringLiteral("IMM");
        doc.tempoBpm = 300;
        doc.numerator = 1;
        doc.lengthTicks = kKorgPpqn;
        doc.elements.resize(15);
        doc.elements[0] = mkElem(KorgStyleElementId::Var1, {mkTrack(9, 120, 64, 96, true, 36)});
        doc.elements[2] = mkElem(KorgStyleElementId::Var3, {mkTrack(9, 122, 66, 98, true, 38)});
        doc.elements[3] = mkElem(KorgStyleElementId::Var4, {mkTrack(9, 123, 67, 99, true, 40)});
        doc.elements[13] = mkElem(KorgStyleElementId::Fill3, {mkTrack(9, 121, 65, 97, true, 39)});

        auto enc = [](int msb, int lsb, int pc) { return msb * 10000 + lsb * 100 + pc; };
        std::vector<int> triples;
        int curMsb = -1, curLsb = -1;
        KorgMidiStylePlayer p(
            [&](int ch, std::uint8_t st, std::uint8_t d1, std::uint8_t d2, MappingTrustStatus) {
                if (ch != 9) return;
                const int type = st & 0xF0;
                if (type == 0xB0 && d1 == 0) curMsb = d2;
                else if (type == 0xB0 && d1 == 32) curLsb = d2;
                else if (type == 0xC0 && curMsb >= 0 && curLsb >= 0)
                    triples.push_back(enc(curMsb, curLsb, d1));
            },
            []() {});
        p.setDocument(doc, MappingTrustStatus::Verified);

        // Parado: troca imediata.
        assert(!p.isPlaying());
        p.setActiveElementImmediate(KorgStyleElementId::Var4);
        assert(p.activeElement() == KorgStyleElementId::Var4); // aplicado na hora
        p.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        p.stop();
        auto count = [&](int code) {
            int n = 0;
            for (int v : triples) if (v == code) ++n;
            return n;
        };
        assert(count(enc(123, 67, 99)) >= 1); // comecou ja na VAR4
        assert(count(enc(120, 64, 96)) == 0); // VAR1 nem tocou

        // Tocando + AUTO FILL: base=VAR3, agenda FILL3 -> toca FILL3 e volta a VAR3.
        triples.clear();
        p.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(60));
        p.setActiveElement(KorgStyleElementId::Var3); // base
        p.setActiveElement(KorgStyleElementId::Fill3); // FILL correspondente
        std::this_thread::sleep_for(std::chrono::milliseconds(560));
        p.stop();
        assert(count(enc(121, 65, 97)) >= 1); // FILL3 tocou
        assert(count(enc(122, 66, 98)) >= 1); // VAR3: retorno do FILL (base escolhida)
        assert(count(enc(120, 64, 96)) == 0); // NAO voltou para VAR1 (base obsoleta)
    }

    // 9. P2.4 - Conceitos KORG: armar INTRO parado (volta ao MAIN), destino
    //    durante FILL (one-shot nao e cortado), CV por acorde e transposicao NTT.
    {
        auto enc = [](int msb, int lsb, int pc) { return msb * 10000 + lsb * 100 + pc; };
        struct NoteEv { int ch; int note; };
        std::vector<NoteEv> notes;
        std::vector<int> seq; // triplos Bank/PC na ordem
        int curMsb = -1, curLsb = -1;
        KorgMidiStylePlayer p(
            [&](int ch, std::uint8_t st, std::uint8_t d1, std::uint8_t d2, MappingTrustStatus) {
                const int type = st & 0xF0;
                if (type == 0x90 && d2 > 0) notes.push_back({ch, static_cast<int>(d1)});
                else if (ch == 9 && type == 0xB0 && d1 == 0) curMsb = d2;
                else if (ch == 9 && type == 0xB0 && d1 == 32) curLsb = d2;
                else if (ch == 9 && type == 0xC0 && curMsb >= 0 && curLsb >= 0) {
                    seq.push_back(curMsb * 10000 + curLsb * 100 + d1);
                }
            },
            []() {});

        auto mkT = [](int ch, bool drum, std::uint8_t note, int msb, int lsb, int pc) {
            KorgStyleTrackData t;
            t.midiChannel = ch;
            t.isDrumOrPerc = drum;
            t.msb = msb;
            t.lsb = lsb;
            t.program = pc;
            t.events.push_back({0, 0x90, note, 100});
            return t;
        };
        auto mkCv = [](QList<KorgStyleTrackData> tr, int len) {
            KorgChordVariation cv;
            cv.available = true;
            cv.lengthTicks = len;
            cv.tracks = tr;
            return cv;
        };
        auto mkElem = [&](KorgStyleElementId id, int len, QList<KorgChordVariation> cvs,
                          int slotMaj, int slotMin) {
            KorgStyleElement e;
            e.id = id;
            e.hasData = true;
            e.numerator = 1;
            e.denominator = 4;
            e.lengthTicks = len;
            e.cvWithDataMask = 1;
            e.trackCfg.resize(8);
            for (int i = 0; i < 8; ++i) {
                e.trackCfg[i].keyLo = 0;
                e.trackCfg[i].keyHi = 127;
                e.trackCfg[i].ntt = 0;
            }
            e.chordTable.entryCount = 16;
            e.chordTable.entries[0] = slotMaj; // Major
            e.chordTable.entries[7] = slotMin; // Minor
            e.cvs = cvs;
            return e;
        };

        // (a) Armar INTRO parado: START toca INTRO1 e volta para o MAIN base (VAR1).
        {
            KorgStyleDocument d;
            d.name = QStringLiteral("ARM");
            d.tempoBpm = 300;
            d.numerator = 1;
            d.lengthTicks = kKorgPpqn;
            d.elements.resize(15);
            d.elements[0] = mkElem(KorgStyleElementId::Var1, kKorgPpqn,
                                   {mkCv({mkT(9, true, 36, 120, 64, 96)}, kKorgPpqn)}, 0, 0);
            d.elements[4] = mkElem(KorgStyleElementId::Intro1, kKorgPpqn,
                                   {mkCv({mkT(9, true, 37, 121, 65, 97)}, kKorgPpqn)}, 0, 0);
            p.setDocument(d, MappingTrustStatus::Verified);
            seq.clear();
            p.setActiveElementImmediate(KorgStyleElementId::Var1);
            p.setActiveElementImmediate(KorgStyleElementId::Intro1); // armado parado
            assert(p.activeElement() == KorgStyleElementId::Intro1);
            p.start();
            std::this_thread::sleep_for(std::chrono::milliseconds(520)); // intro 200ms + volta
            assert(p.activeElement() == KorgStyleElementId::Var1); // voltou ao MAIN A
            p.stop();
            int idxIntro = -1, idxVarAfter = -1;
            for (int i = 0; i < static_cast<int>(seq.size()); ++i) {
                if (seq[i] == enc(121, 65, 97) && idxIntro < 0) idxIntro = i;
                if (seq[i] == enc(120, 64, 96) && idxIntro >= 0 && idxVarAfter < 0) idxVarAfter = i;
            }
            assert(idxIntro >= 0);              // INTRO1 tocou
            assert(idxVarAfter > idxIntro);     // e voltou para o VAR1
        }

        // (b) Destino durante FILL: clicar MAIN C durante um FILL de 2 compassos
        //     NAO corta o FILL; a troca so acontece quando ele termina.
        {
            const int twoBars = kKorgPpqn * 2;
            KorgStyleDocument d;
            d.name = QStringLiteral("DEST");
            d.tempoBpm = 300;
            d.numerator = 1;
            d.lengthTicks = kKorgPpqn;
            d.elements.resize(15);
            d.elements[0] = mkElem(KorgStyleElementId::Var1, kKorgPpqn,
                                   {mkCv({mkT(9, true, 36, 120, 64, 96)}, kKorgPpqn)}, 0, 0);
            d.elements[2] = mkElem(KorgStyleElementId::Var3, kKorgPpqn,
                                   {mkCv({mkT(9, true, 38, 123, 67, 99)}, kKorgPpqn)}, 0, 0);
            d.elements[6] = mkElem(KorgStyleElementId::Fill1, twoBars,
                                   {mkCv({mkT(9, true, 39, 121, 65, 97)}, twoBars)}, 0, 0);
            p.setDocument(d, MappingTrustStatus::Verified);
            p.setActiveElementImmediate(KorgStyleElementId::Var1);
            p.start();
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            p.setActiveElement(KorgStyleElementId::Fill1); // aplica na virada (~200ms)
            std::this_thread::sleep_for(std::chrono::milliseconds(200)); // ~260ms: dentro do FILL
            assert(p.activeElement() == KorgStyleElementId::Fill1);
            p.setActiveElement(KorgStyleElementId::Var3); // pede MAIN C durante o FILL
            std::this_thread::sleep_for(std::chrono::milliseconds(150)); // ~410ms: FILL ainda roda
            assert(p.activeElement() == KorgStyleElementId::Fill1); // NAO cortou o FILL
            std::this_thread::sleep_for(std::chrono::milliseconds(420)); // ~830ms: FILL terminou (~600)
            assert(p.activeElement() == KorgStyleElementId::Var3);   // agora sim MAIN C
            p.stop();
        }

        // (c) CV por acorde (ChordTable) + NTT: C maior -> CV0; A menor -> CV1 transposto.
        {
            // 8 trilhas na ordem Korg: Drum, Perc, Bass, Acc1..Acc5.
            auto eightTracks = [&](std::uint8_t accNote) {
                QList<KorgStyleTrackData> tr;
                tr.append(mkT(9, true, 36, 120, 64, 96));  // 0 Drum
                tr.append(mkT(10, true, 0, 0, 0, 0));      // 1 Perc (sem nota)
                tr.append(mkT(8, false, 48, 120, 64, 40)); // 2 Bass (C3)
                tr.append(mkT(11, false, accNote, 120, 64, 50)); // 3 Acc1 (cv0=60, cv1=62)
                for (int i = 4; i < 8; ++i) tr.append(mkT(11 + (i - 3), false, 0, 0, 0, 0));
                return tr;
            };
            KorgStyleDocument d;
            d.name = QStringLiteral("CVNTT");
            d.tempoBpm = 300;
            d.numerator = 1;
            d.lengthTicks = kKorgPpqn;
            d.elements.resize(15);
            d.elements[0] = mkElem(KorgStyleElementId::Var1, kKorgPpqn,
                                   {mkCv(eightTracks(60), kKorgPpqn),
                                    mkCv(eightTracks(62), kKorgPpqn)},
                                   0, 1); // Major->CV0, Minor->CV1
            p.setDocument(d, MappingTrustStatus::Verified);
            p.setActiveElementImmediate(KorgStyleElementId::Var1);
            auto hasNote = [&](int ch, int note) {
                for (const auto& n : notes)
                    if (n.ch == ch && n.note == note) return true;
                return false;
            };

            // C maior: CV0, sem transposicao (Acc1=60, Bass=48, Drum=36 inalterado).
            notes.clear();
            p.setChord(0, 0, 0, true);
            p.start();
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
            p.stop();
            assert(hasNote(11, 60)); // Acc1 do CV0 em C
            assert(hasNote(8, 48));  // Bass C
            assert(hasNote(9, 36));  // Drum nunca transpoe

            // A menor: CV1 (ChordTable slot Min), Acc1 62->59 (B, delta mais proximo), Bass 48->45, Drum 36 fixo.
            notes.clear();
            p.setChord(9, 1, 9, true);
            p.start();
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
            p.stop();
            assert(hasNote(11, 59)); // Acc1 CV1 transposta p/ A menor (B, mais proximo)
            assert(hasNote(8, 45));  // Bass -> A (mais proximo)
            assert(hasNote(9, 36));  // Drum fixo

            // Troca de acorde AO VIVO: C maior -> A menor agenda a troca de CV na virada.
            notes.clear();
            p.setChord(0, 0, 0, true);
            p.start();
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            p.setChord(9, 1, 9, true);
            std::this_thread::sleep_for(std::chrono::milliseconds(520));
            p.stop();
            int firstC = -1, firstA = -1;
            for (int i = 0; i < static_cast<int>(notes.size()); ++i) {
                if (notes[i].ch == 11 && notes[i].note == 60 && firstC < 0) firstC = i;
                if (notes[i].ch == 11 && notes[i].note == 59 && firstA < 0) firstA = i;
            }
            assert(firstC >= 0);
            assert(firstA >= 0);
            assert(firstC < firstA); // comecou em C e depois trocou para A menor
        }
    }

    // 10. Fase 2 - Mixer: CC7 por trilha com o volume do estilo (TrackConfig expression),
    //     mute/unmute por trilha e override de volume.
    {
        auto mkT = [](int ch, bool drum, std::uint8_t note, int expr) {
            KorgStyleTrackData t;
            t.midiChannel = ch;
            t.isDrumOrPerc = drum;
            t.msb = 120;
            t.lsb = 64;
            t.program = 96;
            t.expression = expr;
            t.events.push_back({0, 0x90, note, 100});
            return t;
        };
        QList<KorgStyleTrackData> tracks = {
            mkT(9, true, 36, 100),  // Drum
            mkT(10, true, 37, 90),  // Perc
            mkT(8, false, 48, 110), // Bass
            mkT(11, false, 60, 127), // Acc1
            mkT(12, false, 62, 118), // Acc2
            mkT(13, false, 64, 115), // Acc3
            mkT(14, false, 65, 112), // Acc4
            mkT(15, false, 67, 108), // Acc5
        };
        KorgStyleElement e;
        e.id = KorgStyleElementId::Var1;
        e.hasData = true;
        e.numerator = 1;
        e.denominator = 4;
        e.lengthTicks = kKorgPpqn;
        e.cvWithDataMask = 1;
        for (int i = 0; i < 8; ++i) {
            KorgTrackConfig tc;
            tc.expression = tracks[i].expression;
            e.trackCfg.append(tc);
        }
        KorgChordVariation cv;
        cv.available = true;
        cv.lengthTicks = kKorgPpqn;
        cv.tracks = tracks;
        e.cvs.append(cv);
        KorgStyleDocument doc;
        doc.name = QStringLiteral("MIX");
        doc.tempoBpm = 300;
        doc.numerator = 1;
        doc.lengthTicks = kKorgPpqn;
        doc.elements.resize(15);
        doc.elements[0] = e;

        std::mutex mtx;
        std::map<int, int> cc7;
        KorgMidiStylePlayer p(
            [&](int ch, std::uint8_t st, std::uint8_t d1, std::uint8_t d2, MappingTrustStatus) {
                if ((st & 0xF0) == 0xB0 && d1 == 7) {
                    std::lock_guard<std::mutex> lk(mtx);
                    cc7[ch] = d2;
                }
            },
            []() {});
        p.setDocument(doc, MappingTrustStatus::Verified);
        p.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        auto cc7Of = [&](int ch) {
            std::lock_guard<std::mutex> lk(mtx);
            auto it = cc7.find(ch);
            return (it == cc7.end()) ? -1 : it->second;
        };
        assert(cc7Of(9) == 100);   // Drum
        assert(cc7Of(10) == 90);   // Perc
        assert(cc7Of(8) == 110);   // Bass
        assert(cc7Of(11) == 127);  // Acc1
        assert(cc7Of(15) == 108);  // Acc5

        p.setTrackMute(0, true);  // mute drums
        assert(cc7Of(9) == 0);
        p.setTrackMute(0, false); // unmute
        assert(cc7Of(9) == 100);
        p.setTrackVolume(2, 42);  // override bass
        assert(cc7Of(8) == 42);
        p.setTrackVolume(2, -1);  // volta ao volume do estilo
        assert(cc7Of(8) == 110);

        // MIXER MIDI 16 -> trilhas Korg por canal (9=Drum,10=Perc,8=Bass,11..15=Acc1..5)
        assert(p.setTrackMuteByChannel(9, true));
        assert(cc7Of(9) == 0);
        assert(p.setTrackMuteByChannel(9, false));
        assert(cc7Of(9) == 100);
        assert(p.setTrackVolumeByChannel(8, 55));
        assert(cc7Of(8) == 55);
        assert(p.setTrackVolumeByChannel(8, -1));
        assert(cc7Of(8) == 110);
        assert(p.setTrackMuteByChannel(11, true)); // Acc1
        assert(cc7Of(11) == 0);
        assert(p.setTrackMuteByChannel(11, false));
        assert(cc7Of(11) == 127);
        assert(!p.setTrackMuteByChannel(3, true)); // ch3 nao e trilha de estilo
        assert(!p.setTrackVolumeByChannel(0, 10));
        p.stop();
    }
    // 11. Fase 3 - FADE IN/OUT (ramp de CC7) e RESET ao compasso 1.
    {
        const int kLen = kKorgPpqn * 4; // secao de 4 compassos (para ver barra 2 e voltar a 1)
        KorgStyleTrackData track;
        track.midiChannel = 9;
        track.isDrumOrPerc = true;
        track.msb = 120;
        track.lsb = 64;
        track.program = 96;
        track.expression = 100;
        track.events.push_back({0, 0x90, 36, 100});
        KorgStyleElement e;
        e.id = KorgStyleElementId::Var1;
        e.hasData = true;
        e.numerator = 1;
        e.denominator = 4;
        e.lengthTicks = kLen;
        e.cvWithDataMask = 1;
        KorgTrackConfig tc;
        tc.expression = 100;
        e.trackCfg.append(tc);
        KorgChordVariation cv;
        cv.available = true;
        cv.lengthTicks = kLen;
        cv.tracks.append(track);
        e.cvs.append(cv);
        KorgStyleDocument doc;
        doc.name = QStringLiteral("FADE");
        doc.tempoBpm = 300;
        doc.numerator = 1;
        doc.lengthTicks = kLen;
        doc.elements.resize(15);
        doc.elements[0] = e;

        std::mutex mtx;
        std::vector<int> cc7seq;
        int panicCount = 0;
        KorgMidiStylePlayer p(
            [&](int ch, std::uint8_t st, std::uint8_t d1, std::uint8_t d2, MappingTrustStatus) {
                if (ch == 9 && (st & 0xF0) == 0xB0 && d1 == 7) {
                    std::lock_guard<std::mutex> lk(mtx);
                    cc7seq.push_back(d2);
                }
            },
            [&]() {
                std::lock_guard<std::mutex> lk(mtx);
                ++panicCount;
            });
        auto snapshot = [&](int* first, int* last, int* count) {
            std::lock_guard<std::mutex> lk(mtx);
            *first = cc7seq.empty() ? -1 : cc7seq.front();
            *last = cc7seq.empty() ? -1 : cc7seq.back();
            *count = static_cast<int>(cc7seq.size());
        };
        p.setDocument(doc, MappingTrustStatus::Verified);
        p.setActiveElementImmediate(KorgStyleElementId::Var1);

        // FADE IN (150ms): comeca zerado e sobe ate o volume cheio (100).
        p.armFadeIn(150);
        p.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(350));
        assert(p.isPlaying());
        {
            int first = -1, last = -1, count = 0;
            snapshot(&first, &last, &count);
            assert(first == 0);   // comecou zerado
            assert(last == 100);  // terminou no volume cheio
            assert(count >= 3);   // houve rampa
        }
        p.stop();

        // FADE OUT (150ms): rampa ate 0, para o player e dispara panic.
        {
            std::lock_guard<std::mutex> lk(mtx);
            cc7seq.clear();
        }
        p.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(160));
        assert(p.isPlaying());
        int panicsBefore = 0;
        {
            std::lock_guard<std::mutex> lk(mtx);
            panicsBefore = panicCount;
        }
        p.startFadeOut(150);
        std::this_thread::sleep_for(std::chrono::milliseconds(400));
        assert(!p.isPlaying()); // parou sozinho no fim do fade-out
        {
            int first = -1, last = -1, count = 0;
            snapshot(&first, &last, &count);
            assert(last == 0);
        }
        {
            std::lock_guard<std::mutex> lk(mtx);
            assert(panicCount > panicsBefore);
        }

        // RESET ao compasso 1: toca, avanca para o compasso 2 e volta.
        p.cancelFade();
        p.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(260));
        assert(p.currentBar() >= 2);
        p.resetToBarStart();
        std::this_thread::sleep_for(std::chrono::milliseconds(90));
        assert(p.currentBar() == 1);
        p.stop();
    }

    // 12. Fase 4 - BASS INVERSION (baixo na nota mais grave) e MANUAL BASS.
    {
        auto mkT = [](int ch, bool drum, std::uint8_t note) {
            KorgStyleTrackData t;
            t.midiChannel = ch;
            t.isDrumOrPerc = drum;
            t.msb = 120;
            t.lsb = 64;
            t.program = 96;
            if (note > 0) t.events.push_back({0, 0x90, note, 100});
            return t;
        };
        QList<KorgStyleTrackData> tracks = {
            mkT(9, true, 36),   // 0 Drum
            mkT(10, true, 0),   // 1 Perc (vazio)
            mkT(8, false, 55),  // 2 Bass (G3)
            mkT(11, false, 60), // 3 Acc1
            mkT(12, false, 0), mkT(13, false, 0), mkT(14, false, 0), mkT(15, false, 0),
        };
        KorgStyleElement e;
        e.id = KorgStyleElementId::Var1;
        e.hasData = true;
        e.numerator = 1;
        e.denominator = 4;
        e.lengthTicks = kKorgPpqn;
        e.cvWithDataMask = 1;
        e.trackCfg.resize(8);
        KorgChordVariation cv;
        cv.available = true;
        cv.lengthTicks = kKorgPpqn;
        cv.tracks = tracks;
        e.cvs.append(cv);
        KorgStyleDocument doc;
        doc.name = QStringLiteral("BASS");
        doc.tempoBpm = 300;
        doc.numerator = 1;
        doc.lengthTicks = kKorgPpqn;
        doc.elements.resize(15);
        doc.elements[0] = e;

        std::mutex mtx;
        std::vector<std::pair<int, int>> notes; // (ch, note-on)
        KorgMidiStylePlayer p(
            [&](int ch, std::uint8_t st, std::uint8_t d1, std::uint8_t d2, MappingTrustStatus) {
                if ((st & 0xF0) == 0x90 && d2 > 0) {
                    std::lock_guard<std::mutex> lk(mtx);
                    notes.emplace_back(ch, static_cast<int>(d1));
                }
            },
            []() {});
        auto has = [&](int ch, int note) {
            std::lock_guard<std::mutex> lk(mtx);
            for (const auto& n : notes) {
                if (n.first == ch && n.second == note) return true;
            }
            return false;
        };
        auto clear = [&]() {
            std::lock_guard<std::mutex> lk(mtx);
            notes.clear();
        };
        p.setDocument(doc, MappingTrustStatus::Verified);
        p.setActiveElementImmediate(KorgStyleElementId::Var1);
        p.setChord(0, 0, 4, true); // C maior com E no baixo (inversao)

        // (a) BASS INVERSION OFF (default): baixo usa a fundamental (root=0) -> G3 55 fica 55.
        clear();
        p.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        p.stop();
        assert(has(8, 55));
        assert(!has(8, 59));

        // (b) BASS INVERSION ON: baixo segue a nota mais grave (bass=4) -> 55 vira 59.
        p.setBassInversion(true);
        clear();
        p.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        p.stop();
        assert(has(8, 59));
        assert(!has(8, 55));

        // (c) MANUAL BASS: silencia a linha do baixo do estilo e toca o baixo manual (48+root).
        p.setBassInversion(false);
        p.setManualBassEnabled(true);
        clear();
        p.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(130));
        assert(has(8, 48));   // C3 (root 0) manual
        assert(!has(8, 55));  // linha do estilo (G3) silenciada
        clear();
        p.setChord(9, 1, 9, true); // A menor (root 9)
        std::this_thread::sleep_for(std::chrono::milliseconds(130));
        assert(has(8, 57));   // A3 manual (48+9)
        // Desliga manual bass: linha do estilo volta no proximo compasso (root 9: 55 -> 52).
        p.setManualBassEnabled(false);
        clear();
        std::this_thread::sleep_for(std::chrono::milliseconds(450));
        assert(has(8, 52));
        p.stop();
    }

    // 13. UI/VOLUME - MASTER e BALANCE lado STYLE (permille) no KorgMidiStylePlayer.
    {
        KorgStyleTrackData track;
        track.midiChannel = 9;
        track.isDrumOrPerc = true;
        track.msb = 120;
        track.lsb = 64;
        track.program = 96;
        track.expression = 100;
        track.events.push_back({0, 0x90, 36, 100});
        KorgStyleElement e;
        e.id = KorgStyleElementId::Var1;
        e.hasData = true;
        e.numerator = 1;
        e.denominator = 4;
        e.lengthTicks = kKorgPpqn;
        e.cvWithDataMask = 1;
        KorgTrackConfig tc;
        tc.expression = 100;
        e.trackCfg.append(tc);
        KorgChordVariation cv;
        cv.available = true;
        cv.lengthTicks = kKorgPpqn;
        cv.tracks.append(track);
        e.cvs.append(cv);
        KorgStyleDocument doc;
        doc.name = QStringLiteral("VOL");
        doc.tempoBpm = 300;
        doc.numerator = 1;
        doc.lengthTicks = kKorgPpqn;
        doc.elements.resize(15);
        doc.elements[0] = e;

        std::mutex mtx;
        int lastCc7 = -1;
        KorgMidiStylePlayer p(
            [&](int ch, std::uint8_t st, std::uint8_t d1, std::uint8_t d2, MappingTrustStatus) {
                if (ch == 9 && (st & 0xF0) == 0xB0 && d1 == 7) {
                    std::lock_guard<std::mutex> lk(mtx);
                    lastCc7 = d2;
                }
            },
            []() {});
        auto cc7 = [&]() {
            std::lock_guard<std::mutex> lk(mtx);
            return lastCc7;
        };
        p.setDocument(doc, MappingTrustStatus::Verified);
        p.setActiveElementImmediate(KorgStyleElementId::Var1);

        p.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
        assert(cc7() == 100);
        p.stop();

        p.setMasterGainPermille(500); // MASTER 50%
        p.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
        assert(cc7() == 50);
        p.stop();

        p.setMasterGainPermille(1000);
        p.setStyleBalanceGainPermille(200); // BALANCE: STYLE em 20%
        p.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
        assert(cc7() == 20);
        p.stop();

        p.setStyleBalanceGainPermille(1000);
        p.setMasterGainPermille(0); // MASTER 0 = silencio
        p.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
        assert(cc7() == 0);
        p.stop();
        p.setMasterGainPermille(1000);
    }

    std::cout << "KorgMidiStylePlayerTests: ALL PASSED\n";
    return 0;
}
