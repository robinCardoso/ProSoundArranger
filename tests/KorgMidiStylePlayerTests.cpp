#include "core/KorgMidiStylePlayer.hpp"
#include "midi/MidiFirewall.hpp"

#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>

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

        player.setChordRootSemitones(5); // F
        player.setDocument(doc, MappingTrustStatus::Verified);
        player.start();
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        player.stop();

        assert(sentDrumNote == 36); // Bateria não transpôs
        assert(sentBassNote == 53); // Baixo transpôs (+5)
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

    std::cout << "KorgMidiStylePlayerTests: ALL PASSED\n";
    return 0;
}
