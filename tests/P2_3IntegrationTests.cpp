// P2.3 - Integracao end-to-end: player Korg + RhythmStrip, nos 5 cenarios do
// bug manual (BPM 0, parado=imediato, tocando=virada, AUTO FILL MAIN->FILL,
// log de simulacao). Espelha a decisao feita no MainWindow.
#include "core/KorgMidiStylePlayer.hpp"
#include "midi/MidiSecurityTypes.hpp"
#include "ui/widgets/RhythmStrip.hpp"

#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>

#include <QApplication>
#include <QFrame>
#include <QPushButton>
#include <QString>
#include <QStringList>

using namespace prosound::core;
using namespace prosound::ui;
using namespace prosound::midi;

namespace {
bool ledOn(QPushButton* b) {
    if (!b) return false;
    if (auto* led = b->findChild<QFrame*>(QStringLiteral("hwLed"))) {
        return led->property("ledOn").toBool();
    }
    return false;
}

int enc(int msb, int lsb, int pc) { return msb * 10000 + lsb * 100 + pc; }

KorgStyleTrackData mkTrack(int ch, int msb, int lsb, int pc, bool drum, std::uint8_t note) {
    KorgStyleTrackData t;
    t.midiChannel = ch;
    t.msb = msb;
    t.lsb = lsb;
    t.program = pc;
    t.isDrumOrPerc = drum;
    t.events.push_back({0, 0x90, note, 100});
    return t;
}

KorgStyleElement mkElem(KorgStyleElementId id, int msb, int lsb, int pc, std::uint8_t note) {
    KorgStyleElement e;
    e.id = id;
    e.hasData = true;
    e.numerator = 1;
    e.denominator = 4;
    e.lengthTicks = kKorgPpqn;
    e.cvWithDataMask = 1;
    KorgChordVariation cv;
    cv.available = true;
    cv.tracks.append(mkTrack(9, msb, lsb, pc, true, note));
    cv.lengthTicks = kKorgPpqn;
    e.cvs.append(cv);
    return e;
}
} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);

    // Doc sintetico: VAR1..4 (0..3) e FILL1..4 (6,7,13,14) com Bank/PC distintos.
    KorgStyleDocument doc;
    doc.name = QStringLiteral("P23Integration");
    doc.tempoBpm = 300; // 0.2 s por compasso
    doc.numerator = 1;
    doc.lengthTicks = kKorgPpqn;
    doc.elements.resize(15);
    doc.elements[0] = mkElem(KorgStyleElementId::Var1, 120, 64, 96, 36);  // MAIN A
    doc.elements[1] = mkElem(KorgStyleElementId::Var2, 121, 65, 97, 37);  // MAIN B
    doc.elements[2] = mkElem(KorgStyleElementId::Var3, 122, 66, 98, 38);  // MAIN C
    doc.elements[3] = mkElem(KorgStyleElementId::Var4, 123, 67, 99, 39);  // MAIN D
    doc.elements[6] = mkElem(KorgStyleElementId::Fill1, 124, 68, 100, 40); // FILL1
    doc.elements[7] = mkElem(KorgStyleElementId::Fill2, 125, 69, 101, 41); // FILL2
    doc.elements[13] = mkElem(KorgStyleElementId::Fill3, 126, 70, 102, 42); // FILL3
    doc.elements[14] = mkElem(KorgStyleElementId::Fill4, 127, 71, 103, 43); // FILL4

    std::vector<int> triples;
    int curMsb = -1, curLsb = -1;
    KorgMidiStylePlayer player(
        [&](int ch, std::uint8_t st, std::uint8_t d1, std::uint8_t d2, MappingTrustStatus) {
            if (ch != 9) return;
            const int type = st & 0xF0;
            if (type == 0xB0 && d1 == 0) curMsb = d2;
            else if (type == 0xB0 && d1 == 32) curLsb = d2;
            else if (type == 0xC0 && curMsb >= 0 && curLsb >= 0)
                triples.push_back(enc(curMsb, curLsb, d1));
        },
        []() {});
    player.setDocument(doc, MappingTrustStatus::Verified);

    RhythmStrip strip;
    strip.setStyleLoaded(true);
    strip.setKorgElementMode(true);
    QVector<bool> avail(15, true);
    strip.setElementAvailability(avail);
    strip.setActiveElement(0);

    static const int kFillForMain[4] = {6, 7, 13, 14};
    QStringList simLog;
    auto sectionClick = [&](int id) {
        const bool playing = player.isPlaying();
        const bool autoFillOn = strip.autoFillEnabled();
        const bool isMain = (id >= 0 && id <= 3);
        if (!playing) {
            player.setActiveElementImmediate(static_cast<KorgStyleElementId>(id));
            strip.setActiveElement(id);
            strip.setPendingElement(-1);
            simLog << QStringLiteral("SIM SECT pedido=%1 -> imediato").arg(id);
        } else if (isMain && autoFillOn) {
            player.setActiveElement(static_cast<KorgStyleElementId>(id));
            player.setActiveElement(static_cast<KorgStyleElementId>(kFillForMain[id]));
            strip.setPendingElement(id);
            simLog << QStringLiteral("SIM SECT pedido=%1 -> aguarda virada").arg(id);
        } else {
            player.setActiveElement(static_cast<KorgStyleElementId>(id));
            strip.setPendingElement(id);
            simLog << QStringLiteral("SIM SECT pedido=%1 -> aguarda virada").arg(id);
        }
    };
    auto count = [&](int code) {
        int n = 0;
        for (int v : triples) if (v == code) ++n;
        return n;
    };

    // (1) Parado + AUTO FILL OFF -> MAIN D imediato, so ele aceso.
    strip.autoFillButton()->setChecked(false);
    assert(!player.isPlaying());
    sectionClick(3); // MAIN D
    assert(player.activeElement() == KorgStyleElementId::Var4);
    assert(strip.mainButton(3)->isChecked());
    assert(ledOn(strip.mainButton(3)));
    assert(!ledOn(strip.mainButton(0))); // MAIN A apagado
    assert(simLog.last().contains(QStringLiteral("imediato")));

    // (2) Tocando + AUTO FILL OFF -> pisca e entra na virada.
    strip.setActiveElement(0);
    triples.clear();
    player.start();
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    sectionClick(3); // MAIN D
    assert(ledOn(strip.mainButton(3)));   // pending piscando (liga)
    strip.setActiveElement(3);            // simula o sync na virada
    strip.setPendingElement(-1);
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    assert(player.activeElement() == KorgStyleElementId::Var4);
    assert(count(enc(123, 67, 99)) >= 1); // MAIN D tocou
    player.stop();

    // (3) Tocando + AUTO FILL ON -> MAIN C: toca FILL3 e depois entra MAIN C.
    strip.autoFillButton()->setChecked(true);
    triples.clear();
    player.start();
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    sectionClick(2); // MAIN C
    std::this_thread::sleep_for(std::chrono::milliseconds(560));
    player.stop();
    assert(count(enc(126, 70, 102)) >= 1); // FILL3 tocou
    assert(count(enc(122, 66, 98)) >= 1);  // MAIN C entrou (retorno do FILL)
    assert(simLog.last().contains(QStringLiteral("aguarda virada")));

    // (4) Parado + AUTO FILL ON -> troca imediata sem FILL (MAIN B).
    strip.autoFillButton()->setChecked(true);
    assert(!player.isPlaying());
    triples.clear();
    sectionClick(1); // MAIN B
    assert(player.activeElement() == KorgStyleElementId::Var2);
    assert(ledOn(strip.mainButton(1)));
    assert(simLog.last().contains(QStringLiteral("imediato")));
    player.start();
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    player.stop();
    assert(count(enc(125, 69, 101)) == 0); // FILL2 NAO tocou (sem FILL no parado)

    // (5) BPM 0 no arquivo -> clock interno 120 (relogio anda; display = 0).
    KorgStyleDocument bpm0;
    bpm0.name = QStringLiteral("BPM0");
    bpm0.tempoBpm = 0;
    bpm0.numerator = 1;
    bpm0.lengthTicks = kKorgPpqn;
    bpm0.tracks.append(mkTrack(9, 120, 64, 96, true, 36));
    bpm0.tracks[0].events.push_back({100, 0x90, 38, 100});
    bpm0.tracks[0].events.push_back({200, 0x90, 40, 100});
    int notes = 0;
    KorgMidiStylePlayer p0(
        [&](int, int st, std::uint8_t, std::uint8_t, MappingTrustStatus) {
            if ((st & 0xF0) == 0x90) ++notes;
        },
        []() {});
    p0.setDocument(bpm0, MappingTrustStatus::Verified);
    assert(p0.bpm() == 120); // interno; display continua 0
    p0.start();
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    p0.stop();
    assert(notes >= 3);

    std::cout << "P2_3IntegrationTests: ALL PASSED\n";
    return 0;
}
