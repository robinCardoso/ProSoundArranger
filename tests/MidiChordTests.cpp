#include "core/ArrangerCore.hpp"
#include "core/ChordRecognizer.hpp"
#include "midi/MidiInputManager.hpp"
#include "midi/MidiOutputManager.hpp"

#include <QCoreApplication>
#include <cassert>
#include <iostream>

using namespace prosound;

static void testChordRecognizerBasics() {
    core::ChordRecognizer rec;

    // No active notes -> "---"
    assert(!rec.recognize().valid);
    assert(rec.recognize().name == "---");

    // Insufficient notes (1 and 2 notes) -> "---"
    rec.noteOn(60, 100); // C4
    assert(!rec.recognize().valid);
    assert(rec.recognize().name == "---");

    rec.noteOn(64, 100); // E4
    assert(!rec.recognize().valid);
    assert(rec.recognize().name == "---");

    // Complete C Major triad (C4, E4, G4)
    rec.noteOn(67, 100); // G4
    auto res = rec.recognize();
    assert(res.valid);
    assert(res.name == "C");

    // Repeated Note On should be idempotent
    rec.noteOn(60, 90);
    assert(rec.recognize().name == "C");

    // Note On with velocity 0 releases note
    rec.noteOn(67, 0);
    assert(!rec.recognize().valid);
    assert(rec.recognize().name == "---");

    // Note Off releases remaining notes
    rec.noteOff(60);
    rec.noteOff(64);
    assert(rec.activeNoteCount() == 0);
    assert(rec.recognize().name == "---");
}

static void testOctavesAndInversions() {
    core::ChordRecognizer rec;

    // C Major spread across octaves (C3, E4, G5)
    rec.noteOn(48, 100); // C3
    rec.noteOn(64, 100); // E4
    rec.noteOn(79, 100); // G5
    assert(rec.recognize().name == "C");
    rec.clear();

    // First inversion C/E (E3, G3, C4)
    rec.noteOn(52, 100); // E3
    rec.noteOn(55, 100); // G3
    rec.noteOn(60, 100); // C4
    auto res = rec.recognize();
    assert(res.valid);
    assert(res.name == "C/E");
    rec.clear();

    // Am7 in root position (A2, C3, E3, G3)
    rec.noteOn(45, 100);
    rec.noteOn(48, 100);
    rec.noteOn(52, 100);
    rec.noteOn(55, 100);
    assert(rec.recognize().name == "Am7");
    rec.clear();

    // Partial release: G7 -> release 7th (F) -> G Major
    rec.noteOn(55, 100); // G3
    rec.noteOn(59, 100); // B3
    rec.noteOn(62, 100); // D4
    rec.noteOn(65, 100); // F4
    assert(rec.recognize().name == "G7");
    rec.noteOff(65);
    assert(rec.recognize().name == "G");
}

static void testAmbiguousAndInvalid() {
    core::ChordRecognizer rec;

    // Chromatic cluster (C4, C#4, D4) -> Unknown
    rec.noteOn(60, 100);
    rec.noteOn(61, 100);
    rec.noteOn(62, 100);
    auto res = rec.recognize();
    assert(!res.valid);
    assert(res.name == "Unknown");
}

static void testMidiInputInjectionAndCore(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    core::ArrangerCore core;
    midi::MidiInputManager midiMgr;

    QObject::connect(&midiMgr, &midi::MidiInputManager::noteOnReceived,
                     [&core](std::uint8_t, std::uint8_t note, std::uint8_t vel) {
                         core.handleMidiNoteOn(note, vel);
                     });
    QObject::connect(&midiMgr, &midi::MidiInputManager::noteOffReceived,
                     [&core](std::uint8_t, std::uint8_t note) {
                         core.handleMidiNoteOff(note);
                     });

    int lastCcCh = -1, lastCc = -1, lastCcVal = -1;
    int lastPbCh = -1, lastPbVal = -1;
    QByteArray lastSysEx;
    QObject::connect(&midiMgr, &midi::MidiInputManager::controlChangeReceived,
                     [&](int ch, int cc, int val) { lastCcCh = ch; lastCc = cc; lastCcVal = val; });
    QObject::connect(&midiMgr, &midi::MidiInputManager::pitchBendReceived,
                     [&](int ch, int val) { lastPbCh = ch; lastPbVal = val; });
    QObject::connect(&midiMgr, &midi::MidiInputManager::sysExReceived,
                     [&](const QByteArray& data) { lastSysEx = data; });

    midiMgr.injectRawMessage({0xB2, 64, 127}); // CC 64 on ch 2
    assert(lastCcCh == 2 && lastCc == 64 && lastCcVal == 127);

    midiMgr.injectRawMessage({0xE1, 0x00, 0x40}); // Center PitchBend (8192) on ch 1
    assert(lastPbCh == 1 && lastPbVal == 8192);

    midiMgr.injectRawMessage({0xF0, 0x42, 0x30, 0x00, 0x01, 0xF7}); // Korg SysEx
    assert(lastSysEx.size() == 6 && static_cast<unsigned char>(lastSysEx[0]) == 0xF0);

    midi::MidiOutputManager midiOut;
    assert(!midiOut.isOpen());
    midiOut.sendBankAndProgram(0, 121, 0, 0); // Safe no-op when closed
    midiOut.sendSysEx({0xF0, 0x42, 0xF7});

    // Inject Fmaj7 via raw MIDI bytes
    midiMgr.injectRawMessage({0x90, 53, 100}); // F3
    midiMgr.injectRawMessage({0x90, 57, 100}); // A3
    midiMgr.injectRawMessage({0x90, 60, 100}); // C4
    midiMgr.injectRawMessage({0x90, 64, 100}); // E4
    assert(core.currentChord().valid);
    assert(core.currentChord().name == "Fmaj7");

    // Release E4 with Note On velocity 0 -> F
    midiMgr.injectRawMessage({0x90, 64, 0});
    assert(core.currentChord().name == "F");

    // Invalid/short MIDI message should be ignored safely
    midiMgr.injectRawMessage({0x90, 60});
    assert(core.currentChord().name == "F");

    // Unavailable port index should fail gracefully
    assert(!midiMgr.openPort(9999));
}

int main(int argc, char* argv[]) {
    testChordRecognizerBasics();
    testOctavesAndInversions();
    testAmbiguousAndInvalid();
    testMidiInputInjectionAndCore(argc, argv);
    std::cout << "All MIDI & ChordRecognizer tests passed!" << std::endl;
    return 0;
}
