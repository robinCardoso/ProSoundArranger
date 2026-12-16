#pragma once

#include "audio/ISoundSource.hpp"
#include "core/SoundCatalog.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace prosound::audio {

enum class Sf2Backend {
    TinySoundFont = 0,
    FluidSynth
};

struct ManagedLibrary {
    std::string libraryId;
    std::string path;
    int priority{0};
    std::shared_ptr<ISoundSource> source;
};

/// Manages multiple simultaneously loaded SoundFont (.sf2) instances.
/// Loading and removal happen off the audio thread; renderAudio() mixes all active sources.
class SoundBankManager : public ISoundSource {
public:
    explicit SoundBankManager(std::uint32_t sampleRate = 48000);
    ~SoundBankManager() override = default;

    std::string engineId() const override { return "sf2-bank-manager"; }
    bool loadLibrary(const std::string& path) override { return addLibrary(path, path, 10); }
    std::vector<core::SoundPatchEntry> listPatches() const override;
    bool selectPatch(const core::MidiAddress& address) override;
    void unload() override;

    bool addLibrary(const std::string& libraryId, const std::string& path, int priority = 0);
    bool removeLibrary(const std::string& libraryId);
    bool setPriority(const std::string& libraryId, int priority);

    std::shared_ptr<ISoundSource> getSource(const std::string& libraryId) const;
    void setPreferredBackend(Sf2Backend backend) noexcept { preferredBackend_ = backend; }
    Sf2Backend preferredBackend() const noexcept { return preferredBackend_; }
    static bool isFluidSynthAvailable() noexcept;
    std::vector<ManagedLibrary> listLibraries() const;
    std::size_t libraryCount() const;

    bool selectPatch(const std::string& libraryId, const core::MidiAddress& address);
    std::string activeLibraryId() const;

    void noteOn(int channel, int key, float velocity) noexcept;
    void noteOff(int channel, int key) noexcept;
    void controlChange(int channel, int controller, int value) noexcept;
    void pitchBend(int channel, int value14Bit) noexcept;
    bool selectPatchOnChannel(int channel, const core::MidiAddress& address);

    void setMidiChannelVolume(int channel, int value0To127);
    void setMidiChannelMute(int channel, bool muted);
    void setMidiChannelSolo(int channel, bool soloed);
    std::string presetNameForAddress(const core::MidiAddress& address) const;

    void renderAudio(float* outputBuffer, std::uint32_t frameCount, std::uint32_t channels) noexcept override;

private:
    using Snapshot = std::vector<ManagedLibrary>;

    std::uint32_t sampleRate_{48000};
    Sf2Backend preferredBackend_{Sf2Backend::TinySoundFont};
    mutable std::mutex mutex_;
    std::vector<ManagedLibrary> libraries_;
    std::atomic<std::shared_ptr<const Snapshot>> snapshot_;
    std::string activeLibraryId_;
    std::vector<float> mixScratch_;
};

} // namespace prosound::audio
