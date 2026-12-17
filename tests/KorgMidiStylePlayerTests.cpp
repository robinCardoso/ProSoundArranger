#include "core/KorgMidiStylePlayer.hpp"
#include "midi/MidiFirewall.hpp"

#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>

#include <QFile>
#include <QString>

using namespace prosound::core;
using namespace prosound::midi;

int main() {
    // 1. Drum / Percussion nunca transpõem; Bass / Acc transpõem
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

    std::cout << "KorgMidiStylePlayerTests: ALL PASSED\n";
    return 0;
}
