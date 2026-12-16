#pragma once

#include "audio/ISoundSource.hpp"
#include "core/SpscQueue.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

struct _fluid_hashtable_t;
using fluid_settings_t = _fluid_hashtable_t;
struct _fluid_synth_t;
using fluid_synth_t = _fluid_synth_t;

namespace prosound::audio {

/// FluidSynth (.sf2) implementation of ISoundSource (LGPL-2.1, dynamic linking).
/// Supports SF2.01/2.04 generators, modulators, Reverb, Chorus, sm24, Exclusive Class,
/// and 7th-order interpolation. Loading happens off the audio thread; renderAudio()
/// is lock-free, allocation-free, and I/O-free.
class FluidSynthSource : public ISoundSource {
public:
    explicit FluidSynthSource(std::uint32_t sampleRate = 48000);
    ~FluidSynthSource() override;

    FluidSynthSource(const FluidSynthSource&) = delete;
    FluidSynthSource& operator=(const FluidSynthSource&) = delete;

    std::string engineId() const override { return "fluidsynth"; }
    bool loadLibrary(const std::string& path) override;
    std::vector<core::SoundPatchEntry> listPatches() const override;
    bool selectPatch(const core::MidiAddress& address) override;
    bool selectPatchOnChannel(int channel, const core::MidiAddress& address) override;
    void unload() override;

    void noteOn(int channel, int key, float velocity) noexcept override;
    void noteOff(int channel, int key) noexcept override;
    void controlChange(int channel, int controller, int value) noexcept override;
    void pitchBend(int channel, int value14Bit) noexcept override;

    void setChannelVolume(int channel, int value0To127) override;
    void setChannelMute(int channel, bool muted) override;
    void setChannelSolo(int channel, bool soloed) override;
    int effectiveChannelVolume(int channel) const;
    std::string presetNameForAddress(const core::MidiAddress& address) const override;

    void renderAudio(float* outputBuffer, std::uint32_t frameCount, std::uint32_t channels) noexcept override;

    bool isLoaded() const noexcept { return synth_ != nullptr && sfontId_ >= 0; }
    std::uint64_t droppedCommands() const noexcept override { return droppedCommands_.load(std::memory_order_relaxed); }

private:
    enum class CmdType : std::uint8_t { SelectPreset = 0, NoteOn, NoteOff, ControlChange };
    struct Cmd {
        CmdType type{CmdType::SelectPreset};
        int channel{0};
        int param1{0};
        int param2{0};
    };

    bool enqueueCritical(const Cmd& cmd) noexcept;
    void applyChannelMixerState();

    std::uint32_t sampleRate_{48000};
    fluid_settings_t* settings_{nullptr};
    fluid_synth_t* synth_{nullptr};
    int sfontId_{-1};
    std::string libraryPath_;
    std::vector<core::SoundPatchEntry> patches_;
    std::atomic<std::uint64_t> droppedCommands_{0};
    std::mutex producerMutex_;
    std::array<int, 16> channelVolume_{100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100};
    std::array<int, 16> midiChannelVolume_{127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127};
    std::array<int, 16> lastSentVolume_{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    std::array<bool, 16> channelMuted_{};
    std::array<bool, 16> channelSoloed_{};
    std::array<std::atomic<int>, 16> coalescedCc7_{};
    std::array<std::atomic<int>, 16> coalescedCc11_{};
    std::array<std::atomic<int>, 16> coalescedPitch_{};
    core::SpscQueue<Cmd, 4096> cmdQueue_;
};

} // namespace prosound::audio
