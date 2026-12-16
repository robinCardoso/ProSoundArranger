#include "core/MidiFilePlayer.hpp"

#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

using namespace prosound::core;

namespace {

void writeTempMidi(const std::string& path) {
    // Minimal Format 0 SMF: 480 PPQN, 120 BPM, Lyric "Ola ", Program Change ch1, NoteOn ch1, NoteOff ch1
    const std::vector<std::uint8_t> bytes = {
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0x01, 0xE0,
        'M', 'T', 'r', 'k', 0, 0, 0, 29,
        0x00, 0xFF, 0x05, 0x04, 'O', 'l', 'a', ' ',
        0x00, 0xC1, 0x15,
        0x00, 0xB1, 0x07, 0x64,
        0x00, 0x91, 0x3C, 0x64,
        0x83, 0x60, 0x81, 0x3C, 0x00, // delta 480 ticks = 0.5s at 120 BPM
        0x00, 0xFF, 0x2F, 0x00
    };
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

} // namespace

int main() {
    const std::string tempMid = "test_song.mid";
    writeTempMidi(tempMid);

    MidiFilePlayer player;
    assert(!player.loadFile("nonexistent.mid"));
    assert(player.loadFile(tempMid));
    assert(player.isLoaded());
    assert(player.bpm() == 120);
    assert(player.lyricsText() == "Ola ");
    assert(player.durationSeconds() > 0.45 && player.durationSeconds() < 0.55);
    const auto initStates = player.initialChannelStates();
    assert(initStates[1].program == 0x15);
    assert(initStates[1].volume == 0x64);
    assert(initStates[0].volume == 100);

    std::vector<MidiFileEvent> dispatched;
    player.play();
    assert(player.isPlaying());
    player.advance(0.6, [&](const MidiFileEvent& ev) { dispatched.push_back(ev); });
    assert(!player.isPlaying());
    assert(dispatched.size() == 4);
    assert(dispatched[0].type == MidiFileEventType::ProgramChange && dispatched[0].channel == 1);
    assert(dispatched[1].type == MidiFileEventType::ControlChange && dispatched[1].channel == 1);
    assert(dispatched[2].type == MidiFileEventType::NoteOn && dispatched[2].channel == 1);
    assert(dispatched[3].type == MidiFileEventType::NoteOff && dispatched[3].channel == 1);

    int allNotesOffCount = 0;
    player.stop([&](const MidiFileEvent& ev) {
        if (ev.type == MidiFileEventType::ControlChange && ev.data1 == 123) ++allNotesOffCount;
    });
    assert(allNotesOffCount == 16);
    assert(player.currentTimeSeconds() == 0.0);

    // Pause and Seek cycle
    player.play();
    player.advance(0.1, [&](const MidiFileEvent&) {});
    player.pause();
    assert(!player.isPlaying());
    const double pausedAt = player.currentTimeSeconds();
    player.advance(0.2, [&](const MidiFileEvent&) {});
    assert(player.currentTimeSeconds() == pausedAt); // paused does not advance

    int seekAllNotesOff = 0;
    bool restoredProg = false;
    bool restoredCc7 = false;
    player.seek(0.25, [&](const MidiFileEvent& ev) {
        if (ev.type == MidiFileEventType::ControlChange && ev.data1 == 123) ++seekAllNotesOff;
        if (ev.type == MidiFileEventType::ProgramChange && ev.channel == 1 && ev.data1 == 0x15) restoredProg = true;
        if (ev.type == MidiFileEventType::ControlChange && ev.channel == 1 && ev.data1 == 7 && ev.data2 == 0x64) restoredCc7 = true;
    });
    assert(seekAllNotesOff == 16);
    assert(restoredProg && restoredCc7);
    assert(player.currentTimeSeconds() > 0.24 && player.currentTimeSeconds() < 0.26);

    // Sample-based advanceFrames()
    player.play();
    int noteOffCount = 0;
    player.advanceFrames(24000, 48000, [&](const MidiFileEvent& ev) {
        if (ev.type == MidiFileEventType::NoteOff) ++noteOffCount;
    });
    assert(noteOffCount == 1);

    // Stress test: repeated seeks without drift
    for (int s = 0; s < 10; ++s) {
        const double target = (s % 2 == 0) ? 0.1 : 0.3;
        player.seek(target, [&](const MidiFileEvent&) {});
        assert(player.currentTimeSeconds() > target - 0.01 && player.currentTimeSeconds() < target + 0.01);
    }

    std::filesystem::remove(tempMid);
    std::cout << "MidiFilePlayerTests passed!\n";
    return 0;
}
