#include "midi/KorgMidiRouter.hpp"
#include "core/ArrangerCore.hpp"
#include "core/MidiFilePlayer.hpp"

#include <QCoreApplication>
#include <cassert>
#include <filesystem>
#include <iostream>
#include <tuple>
#include <vector>

using namespace prosound::midi;
using namespace prosound::core;

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    ArrangerCore core;
    KorgMidiRouter router(core);
    router.setOutputTarget(OutputTarget::ExternalKorgMidi);
    router.setSplitPoint(60); // C3

    std::vector<std::tuple<int, int, int>> sentNotesOn;
    std::vector<std::pair<int, int>> sentNotesOff;
    std::vector<std::tuple<int, int, int>> sentCcs;
    std::vector<std::pair<int, int>> sentPitch;
    std::vector<std::tuple<int, int, int, int>> sentProgs;
    std::vector<std::pair<int, int>> sentPc;

    KorgMidiRouter::MidiSink sink;
    sink.noteOn = [&](int ch, int n, int v) { sentNotesOn.emplace_back(ch, n, v); };
    sink.noteOff = [&](int ch, int n) { sentNotesOff.emplace_back(ch, n); };
    sink.controlChange = [&](int ch, int cc, int val) { sentCcs.emplace_back(ch, cc, val); };
    sink.programChange = [&](int ch, int prog) { sentPc.emplace_back(ch, prog); };
    sink.pitchBend = [&](int ch, int val14) { sentPitch.emplace_back(ch, val14); };
    sink.bankAndProgram = [&](int ch, int msb, int lsb, int p) { sentProgs.emplace_back(ch, msb, lsb, p); };
    router.setCustomSink(sink);

    // 1. Split < 60 -> LOW (ch 3) + ArrangerCore chord recognition
    router.handleIncomingNoteOn(48, 100); // C2
    router.handleIncomingNoteOn(52, 100); // E2
    router.handleIncomingNoteOn(55, 100); // G2
    assert(core.currentChord().name == "C");
    assert(sentNotesOn.size() == 3);
    assert(std::get<0>(sentNotesOn[0]) == KorgMidiRouter::kChLow);

    // 2. Split >= 60 -> UP1..UP3 (ch 0, 1, 2), with UP2 muted and UP1 +1 octave
    sentNotesOn.clear();
    router.setVoiceMute(1, true); // mute UP2
    router.setVoiceOctave(0, 1);  // UP1 +1 octave
    router.handleIncomingNoteOn(60, 110);
    assert(sentNotesOn.size() == 2); // UP1 and UP3 only
    assert(std::get<0>(sentNotesOn[0]) == 0 && std::get<1>(sentNotesOn[0]) == 72);
    assert(std::get<0>(sentNotesOn[1]) == 2 && std::get<1>(sentNotesOn[1]) == 60);

    router.handleIncomingNoteOff(60);
    assert(sentNotesOff.size() == 3); // NoteOff sent to UP1..UP3

    // 3. Sustain CC 64 and PitchBend forwarded to audible layers
    sentCcs.clear();
    sentPitch.clear();
    router.handleIncomingControlChange(64, 127);
    assert(sentCcs.size() == 4); // CC 64 forwarded to all 4 layers
    router.handleIncomingPitchBend(12000);
    assert(sentPitch.size() == 3); // UP1, UP3, LOW (UP2 muted)

    // 4. Program / Bank Change
    router.sendVoiceProgram(0, 121, 0, 1);
    assert(sentProgs.size() == 1 && std::get<1>(sentProgs[0]) == 121);

    // 5. SysEx Learn + JSON Persistence
    const std::string tempJson = "test_korg_sysex.json";
    std::filesystem::remove(tempJson);
    router.setPersistencePath(tempJson);
    const QByteArray syx("\xF0\x42\x30\x00\x01\xF7", 6);
    router.setMapping("Start/Stop", KorgMidiRouter::toHexString(syx));
    assert(router.matchSysEx(syx) == "Start/Stop");

    KorgMidiRouter router2(core);
    router2.setPersistencePath(tempJson);
    assert(router2.loadMappings());
    assert(router2.matchSysEx(syx) == "Start/Stop");
    std::filesystem::remove(tempJson);

    // 6. Bank Select (MSB/LSB) + Program Change routing for Korg channels
    sentProgs.clear();
    router.sendBankAndProgram(KorgMidiRouter::kChUp1, 121, 2, 0);
    router.sendBankAndProgram(KorgMidiRouter::kChDrum, 120, 0, 0);
    assert(sentProgs.size() == 2);
    assert(sentProgs[0] == std::make_tuple(0, 121, 2, 0));
    assert(sentProgs[1] == std::make_tuple(9, 120, 0, 0));

    // 7. MidiFilePlayer -> ExternalKorgMidi dispatch, Korg override blocking ProgramChange, and panic CC 123
    sentNotesOn.clear();
    sentNotesOff.clear();
    sentCcs.clear();
    sentPc.clear();
    sentProgs.clear();
    router.setChannelKorgPresetOverride(0, 121, 2, 21); // French/Master Accordion override on ch 0
    assert(sentProgs.size() == 1 && sentProgs[0] == std::make_tuple(0, 121, 2, 21));

    router.dispatchMidiFileEvent(MidiFileEvent{0.0, MidiFileEventType::ControlChange, 0, 0, 0, 8192});   // blocked MSB
    router.dispatchMidiFileEvent(MidiFileEvent{0.0, MidiFileEventType::ControlChange, 0, 32, 0, 8192});  // blocked LSB
    router.dispatchMidiFileEvent(MidiFileEvent{0.0, MidiFileEventType::ProgramChange, 0, 40, 0, 8192});  // blocked PC
    router.dispatchMidiFileEvent(MidiFileEvent{0.0, MidiFileEventType::ProgramChange, 1, 33, 0, 8192});  // allowed on ch 1
    router.dispatchMidiFileEvent(MidiFileEvent{0.0, MidiFileEventType::NoteOn, 0, 64, 110, 8192});
    router.dispatchMidiFileEvent(MidiFileEvent{0.1, MidiFileEventType::NoteOff, 0, 64, 0, 8192});
    assert(sentPc.size() == 1 && sentPc[0] == std::make_pair(1, 33));
    assert(sentCcs.empty());
    assert(sentNotesOn.size() == 1 && sentNotesOn[0] == std::make_tuple(0, 64, 110));
    assert(sentNotesOff.size() == 1 && sentNotesOff[0] == std::make_pair(0, 64));

    router.panicActiveChannels();
    int cc123Count = 0;
    int cc121Count = 0;
    for (const auto& [ch, cc, val] : sentCcs) {
        if (cc == 123 && val == 0) ++cc123Count;
        if (cc == 121 && val == 0) ++cc121Count;
    }
    assert(cc123Count == 16);
    assert(cc121Count == 16);

    // 8. Capture last received CC 0 (MSB) + CC 32 (LSB) + ProgramChange from Korg
    router.handleIncomingControlChange(0, 121);
    router.handleIncomingControlChange(32, 64);
    router.handleIncomingProgramChange(21);
    const auto rec = router.lastReceivedBankAndProgram();
    assert(rec.hasReceived);
    assert(rec.msb == 121 && rec.lsb == 64 && rec.program == 21);

    std::cout << "KorgMidiRouterTests passed!\n";
    return 0;
}
