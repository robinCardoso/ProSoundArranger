#pragma once

#include "core/SoundCatalog.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace prosound::audio {

/// Common interface for sound engines (SF2, SFZ, Samples, Synth).
/// Only renderAudio() is called on the real-time audio thread (must be lock-free, no disk I/O, no allocations).
class ISoundSource {
public:
    virtual ~ISoundSource() = default;

    virtual std::string engineId() const = 0;
    virtual bool loadLibrary(const std::string& path) = 0;
    virtual std::vector<core::SoundPatchEntry> listPatches() const = 0;
    virtual bool selectPatch(const core::MidiAddress& address) = 0;
    virtual void unload() = 0;

    virtual bool selectPatchOnChannel(int channel, const core::MidiAddress& address) {
        return channel == 0 ? selectPatch(address) : false;
    }
    virtual void noteOn(int /*channel*/, int /*key*/, float /*velocity*/) noexcept {}
    virtual void noteOff(int /*channel*/, int /*key*/) noexcept {}
    virtual void controlChange(int /*channel*/, int /*controller*/, int /*value*/) noexcept {}
    virtual void pitchBend(int /*channel*/, int /*value14Bit*/) noexcept {}

    virtual void setChannelVolume(int /*channel*/, int /*value0To127*/) {}
    virtual void setChannelMute(int /*channel*/, bool /*muted*/) {}
    virtual void setChannelSolo(int /*channel*/, bool /*soloed*/) {}
    virtual std::string presetNameForAddress(const core::MidiAddress& /*address*/) const { return {}; }
    virtual std::uint64_t droppedCommands() const noexcept { return 0; }

    // Real-time safe audio rendering
    virtual void renderAudio(float* outputBuffer, std::uint32_t frameCount, std::uint32_t channels) noexcept = 0;
};

} // namespace prosound::audio
