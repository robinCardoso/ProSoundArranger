#include "audio/SoundFontSource.hpp"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

using namespace prosound;

int main() {
    audio::SoundFontSource sf2(48000);

    // 1. Missing/invalid file must fail cleanly
    assert(!sf2.loadLibrary("nonexistent_file.sf2"));
    assert(!sf2.isLoaded());
    assert(sf2.listPatches().empty());
    assert(sf2.activePresetIndex() == -1);

    // 2. Selecting a patch when unloaded returns false
    assert(!sf2.selectPatch(core::MidiAddress{0, 0, 0}));

    // 3. renderAudio() when unloaded outputs silence safely
    std::vector<float> buf(256 * 2, 1.0f);
    sf2.renderAudio(buf.data(), 256, 2);
    for (float s : buf) {
        assert(s == 0.0f);
    }

    if (std::filesystem::exists("sf2/OmegaGMGS2.sf2")) {
        prosound::audio::SoundFontSource chSrc(48000);
        assert(chSrc.loadLibrary("sf2/OmegaGMGS2.sf2"));
        assert(!chSrc.selectPatchOnChannel(-1, prosound::core::MidiAddress{0, 0, 0}));
        assert(!chSrc.selectPatchOnChannel(16, prosound::core::MidiAddress{0, 0, 0}));
        assert(chSrc.selectPatchOnChannel(0, prosound::core::MidiAddress{0, 0, 0}));
        assert(chSrc.selectPatchOnChannel(15, prosound::core::MidiAddress{0, 0, 0}));
        chSrc.controlChange(0, 7, 100);
        chSrc.controlChange(15, 10, 64);
        chSrc.controlChange(0, 64, 127);
        chSrc.pitchBend(0, 8192);
        chSrc.noteOn(0, 60, 0.8f);
        chSrc.noteOn(15, 64, 0.8f);
        chSrc.renderAudio(buf.data(), 256, 2);
        chSrc.noteOff(0, 60);
        chSrc.noteOff(15, 64);

        // Overflow test: push > 4096 commands without draining, verify droppedCommands() > 0 and no block
        for (int i = 0; i < 4500; ++i) {
            chSrc.noteOn(0, 60, 0.5f);
        }
        assert(chSrc.droppedCommands() > 0);

        // Mixer Volume / Mute / Solo & Preset Name tests
        chSrc.setChannelVolume(0, 80);
        chSrc.setChannelVolume(1, 110);
        assert(chSrc.effectiveChannelVolume(0) == 80);
        assert(chSrc.effectiveChannelVolume(1) == 110);

        chSrc.setChannelMute(0, true);
        assert(chSrc.effectiveChannelVolume(0) == 0);
        assert(chSrc.effectiveChannelVolume(1) == 110);
        chSrc.setChannelMute(0, false);
        assert(chSrc.effectiveChannelVolume(0) == 80); // fader preserved

        chSrc.setChannelSolo(0, true);
        assert(chSrc.effectiveChannelVolume(0) == 80);
        assert(chSrc.effectiveChannelVolume(1) == 0);
        chSrc.setChannelSolo(1, true);
        assert(chSrc.effectiveChannelVolume(1) == 110);
        chSrc.setChannelMute(1, true);
        assert(chSrc.effectiveChannelVolume(1) == 0); // mute overrides solo
        chSrc.setChannelMute(1, false);
        chSrc.setChannelSolo(0, false);
        chSrc.setChannelSolo(1, false);
        assert(chSrc.effectiveChannelVolume(0) == 80);
        assert(chSrc.effectiveChannelVolume(1) == 110);

        assert(!chSrc.presetNameForAddress(prosound::core::MidiAddress{0, 0, 0}).empty());
        assert(chSrc.presetNameForAddress(prosound::core::MidiAddress{127, 127, 127}).empty());

        // MIDI CC 7 scales with fader without overwriting fader
        chSrc.setChannelVolume(0, 100);
        chSrc.controlChange(0, 7, 64);
        assert(chSrc.effectiveChannelVolume(0) == (100 * 64) / 127);

        // Regression test: mixer load + NoteOn/NoteOff without dropping NoteOff
        prosound::audio::SoundFontSource loadSrc(48000);
        assert(loadSrc.loadLibrary("sf2/OmegaGMGS2.sf2"));
        for (int i = 0; i < 100; ++i) {
            loadSrc.setChannelVolume(0, 80 + (i % 20));
            loadSrc.noteOn(0, 60, 0.8f);
            loadSrc.noteOff(0, 60);
        }
        assert(loadSrc.droppedCommands() == 0);
        loadSrc.renderAudio(buf.data(), 256, 2);

        // 1. NoteOn -> NoteOff decays to silence; all samples finite
        prosound::audio::SoundFontSource envSrc(48000);
        assert(envSrc.loadLibrary("sf2/OmegaGMGS2.sf2"));
        assert(envSrc.selectPatchOnChannel(0, prosound::core::MidiAddress{0, 0, 0}));
        envSrc.noteOn(0, 60, 0.9f);
        std::vector<float> block(1024 * 2, 0.0f);
        envSrc.renderAudio(block.data(), 1024, 2);
        double peakOn = 0.0;
        for (float s : block) {
            assert(std::isfinite(s));
            peakOn = std::max(peakOn, static_cast<double>(std::abs(s)));
        }
        assert(peakOn > 1e-4);

        envSrc.noteOff(0, 60);
        for (int b = 0; b < 200; ++b) {
            envSrc.renderAudio(block.data(), 1024, 2);
        }
        double peakOff = 0.0;
        for (float s : block) {
            assert(std::isfinite(s));
            peakOff = std::max(peakOff, static_cast<double>(std::abs(s)));
        }
        assert(peakOff < 1e-3);

        // 2. NoteOn with velocity 0 acts as NoteOff
        envSrc.noteOn(0, 60, 0.9f);
        envSrc.renderAudio(block.data(), 1024, 2);
        envSrc.noteOn(0, 60, 0.0f);
        for (int b = 0; b < 200; ++b) {
            envSrc.renderAudio(block.data(), 1024, 2);
        }
        double peakVel0 = 0.0;
        for (float s : block) peakVel0 = std::max(peakVel0, static_cast<double>(std::abs(s)));
        assert(peakVel0 < 1e-3);

        // 3. Sustain pedal (CC 64) holds note across NoteOff until CC 64 = 0
        envSrc.controlChange(0, 64, 127);
        envSrc.noteOn(0, 60, 0.9f);
        envSrc.renderAudio(block.data(), 1024, 2);
        envSrc.noteOff(0, 60);
        for (int b = 0; b < 30; ++b) envSrc.renderAudio(block.data(), 1024, 2);
        double peakSustained = 0.0;
        for (float s : block) peakSustained = std::max(peakSustained, static_cast<double>(std::abs(s)));
        assert(peakSustained > 1e-4);
        envSrc.controlChange(0, 64, 0);
        for (int b = 0; b < 200; ++b) envSrc.renderAudio(block.data(), 1024, 2);
        double peakReleased = 0.0;
        for (float s : block) peakReleased = std::max(peakReleased, static_cast<double>(std::abs(s)));
        assert(peakReleased < 1e-3);

        // 4. CC 121 (Reset All Controllers) preserves Mute/Solo/Fader
        envSrc.setChannelMute(0, true);
        envSrc.controlChange(0, 121, 0);
        assert(envSrc.effectiveChannelVolume(0) == 0);
        envSrc.setChannelMute(0, false);

        // 5. Truncated/malformed SF2 rejected safely
        const std::string badSf2 = "test_truncated.sf2";
        {
            std::ofstream out(badSf2, std::ios::binary);
            out << "RIFF\x10\x00\x00\x00sfbkLIST";
        }
        prosound::audio::SoundFontSource badSrc(48000);
        assert(!badSrc.loadLibrary(badSf2));
        assert(!badSrc.isLoaded());
        std::filesystem::remove(badSf2);
    }

    std::cout << "All SoundFontTests passed!" << std::endl;
    return 0;
}
