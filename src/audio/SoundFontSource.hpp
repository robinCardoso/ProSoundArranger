#pragma once

#include "audio/ISoundSource.hpp"
#include "core/SpscQueue.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

struct tsf;

namespace prosound::audio {

/// SoundFont (.sf2) implementation of ISoundSource using TinySoundFont (MIT).
/// Loading and preset enumeration happen off the audio thread;
/// preset changes and note events are queued lock-free and applied on the audio thread.
class SoundFontSource : public ISoundSource {
public:
    explicit SoundFontSource(std::uint32_t sampleRate = 48000);
    ~SoundFontSource() override;

    SoundFontSource(const SoundFontSource&) = delete;
    SoundFontSource& operator=(const SoundFontSource&) = delete;

    std::string engineId() const override { return "sf2"; }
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

    bool isLoaded() const noexcept { return tsf_ != nullptr; }
    int activePresetIndex() const noexcept { return activePresetIndex_.load(std::memory_order_relaxed); }
    std::uint64_t droppedCommands() const noexcept override { return droppedCommands_.load(std::memory_order_relaxed); }

private:
    enum class Sf2CmdType : std::uint8_t { SelectPreset = 0, NoteOn, NoteOff, ControlChange, PitchBend };
    struct Sf2Command {
        Sf2CmdType type{Sf2CmdType::SelectPreset};
        int channel{0};
        int param1{0};
        int param2{0};
        float vel{0.0f};
    };

    bool enqueueCommand(const Sf2Command& cmd) noexcept;
    void applyChannelMixerState();

    std::uint32_t sampleRate_{48000};
    tsf* tsf_{nullptr};
    std::string libraryPath_;
    std::vector<core::SoundPatchEntry> patches_;
    std::atomic<int> activePresetIndex_{-1};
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
    core::SpscQueue<Sf2Command, 4096> cmdQueue_;
};

} // namespace prosound::audio
