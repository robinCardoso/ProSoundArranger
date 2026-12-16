#define TSF_IMPLEMENTATION
#include "tsf.h"

#include "audio/SoundFontSource.hpp"

#include <algorithm>
#include <cstring>

namespace prosound::audio {

SoundFontSource::SoundFontSource(std::uint32_t sampleRate)
    : sampleRate_(sampleRate) {
    for (auto& a : coalescedCc7_) a.store(-1, std::memory_order_relaxed);
    for (auto& a : coalescedCc11_) a.store(-1, std::memory_order_relaxed);
    for (auto& a : coalescedPitch_) a.store(-1, std::memory_order_relaxed);
}

SoundFontSource::~SoundFontSource() {
    unload();
}

bool SoundFontSource::loadLibrary(const std::string& path) {
    unload();

    tsf* loaded = tsf_load_filename(path.c_str());
    if (!loaded) {
        return false;
    }

    tsf_set_output(loaded, TSF_STEREO_INTERLEAVED, static_cast<int>(sampleRate_), 0.0f);
    tsf_ = loaded;
    libraryPath_ = path;

    const int count = tsf_get_presetcount(tsf_);
    patches_.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        const char* name = tsf_get_presetname(tsf_, i);
        const int bank = tsf_->presets[i].bank;
        const int preset = tsf_->presets[i].preset;

        core::SoundPatchEntry entry;
        entry.address.msb = static_cast<std::uint8_t>((bank >> 7) & 0x7F);
        entry.address.lsb = static_cast<std::uint8_t>(bank & 0x7F);
        entry.address.program = static_cast<std::uint8_t>(preset & 0x7F);
        entry.name = name ? name : ("Preset " + std::to_string(i));
        entry.engineId = "sf2";
        entry.libraryPath = path;
        patches_.push_back(entry);
    }

    if (!patches_.empty()) {
        activePresetIndex_.store(0, std::memory_order_release);
        enqueueCommand(Sf2Command{Sf2CmdType::SelectPreset, 0, 0, 0, 0.0f});
    }
    return true;
}

std::vector<core::SoundPatchEntry> SoundFontSource::listPatches() const {
    return patches_;
}

bool SoundFontSource::enqueueCommand(const Sf2Command& cmd) noexcept {
    std::lock_guard<std::mutex> lock(producerMutex_);
    if (!cmdQueue_.tryPush(cmd)) {
        droppedCommands_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    return true;
}

bool SoundFontSource::selectPatch(const core::MidiAddress& address) {
    return selectPatchOnChannel(0, address);
}

bool SoundFontSource::selectPatchOnChannel(int channel, const core::MidiAddress& address) {
    if (!tsf_ || channel < 0 || channel >= 16) {
        return false;
    }
    for (std::size_t i = 0; i < patches_.size(); ++i) {
        if (patches_[i].address == address) {
            const int idx = static_cast<int>(i);
            activePresetIndex_.store(idx, std::memory_order_release);
            enqueueCommand(Sf2Command{Sf2CmdType::SelectPreset, channel, idx, 0, 0.0f});
            return true;
        }
    }
    return false;
}

void SoundFontSource::noteOn(int channel, int key, float velocity) noexcept {
    if (!tsf_ || channel < 0 || channel >= 16) return;
    enqueueCommand(Sf2Command{Sf2CmdType::NoteOn, channel, key, 0, velocity});
}

void SoundFontSource::noteOff(int channel, int key) noexcept {
    if (!tsf_ || channel < 0 || channel >= 16) return;
    enqueueCommand(Sf2Command{Sf2CmdType::NoteOff, channel, key, 0, 0.0f});
}

void SoundFontSource::controlChange(int channel, int controller, int value) noexcept {
    if (!tsf_ || channel < 0 || channel >= 16) return;
    if (controller == 7) {
        midiChannelVolume_[static_cast<std::size_t>(channel)] = std::clamp(value, 0, 127);
        applyChannelMixerState();
        return;
    }
    if (controller == 11) {
        coalescedCc11_[static_cast<std::size_t>(channel)].store(std::clamp(value, 0, 127), std::memory_order_release);
        return;
    }
    enqueueCommand(Sf2Command{Sf2CmdType::ControlChange, channel, controller, value, 0.0f});
    if (controller == 121) { // Reset All Controllers must preserve mixer fader/mute/solo
        midiChannelVolume_[static_cast<std::size_t>(channel)] = 127;
        lastSentVolume_[static_cast<std::size_t>(channel)] = -1;
        applyChannelMixerState();
    }
}

void SoundFontSource::pitchBend(int channel, int value14Bit) noexcept {
    if (!tsf_ || channel < 0 || channel >= 16) return;
    coalescedPitch_[static_cast<std::size_t>(channel)].store(std::clamp(value14Bit, 0, 16383), std::memory_order_release);
}

void SoundFontSource::setChannelVolume(int channel, int value0To127) {
    if (channel < 0 || channel >= 16) return;
    const std::size_t idx = static_cast<std::size_t>(channel);
    channelVolume_[idx] = std::clamp(value0To127, 0, 127);
    midiChannelVolume_[idx] = 127;
    applyChannelMixerState();
}

void SoundFontSource::setChannelMute(int channel, bool muted) {
    if (channel < 0 || channel >= 16) return;
    channelMuted_[static_cast<std::size_t>(channel)] = muted;
    applyChannelMixerState();
}

void SoundFontSource::setChannelSolo(int channel, bool soloed) {
    if (channel < 0 || channel >= 16) return;
    channelSoloed_[static_cast<std::size_t>(channel)] = soloed;
    applyChannelMixerState();
}

int SoundFontSource::effectiveChannelVolume(int channel) const {
    if (channel < 0 || channel >= 16) return 0;
    bool anySolo = false;
    for (bool s : channelSoloed_) {
        if (s) { anySolo = true; break; }
    }
    const std::size_t idx = static_cast<std::size_t>(channel);
    if (channelMuted_[idx]) return 0;
    if (anySolo && !channelSoloed_[idx]) return 0;
    return (channelVolume_[idx] * midiChannelVolume_[idx]) / 127;
}

void SoundFontSource::applyChannelMixerState() {
    if (!tsf_) return;
    for (int ch = 0; ch < 16; ++ch) {
        const int eff = effectiveChannelVolume(ch);
        if (eff != lastSentVolume_[static_cast<std::size_t>(ch)]) {
            lastSentVolume_[static_cast<std::size_t>(ch)] = eff;
            coalescedCc7_[static_cast<std::size_t>(ch)].store(eff, std::memory_order_release);
        }
    }
}

std::string SoundFontSource::presetNameForAddress(const core::MidiAddress& address) const {
    for (const auto& p : patches_) {
        if (p.address == address) {
            return p.name;
        }
    }
    return {};
}

void SoundFontSource::unload() {
    activePresetIndex_.store(-1, std::memory_order_release);
    patches_.clear();
    libraryPath_.clear();
    if (tsf_) {
        tsf_close(tsf_);
        tsf_ = nullptr;
    }
}

void SoundFontSource::renderAudio(float* outputBuffer, std::uint32_t frameCount, std::uint32_t channels) noexcept {
    if (!outputBuffer || frameCount == 0 || channels == 0) {
        return;
    }
    if (!tsf_ || channels != 2) {
        std::memset(outputBuffer, 0, static_cast<std::size_t>(frameCount) * channels * sizeof(float));
        return;
    }

    // Apply coalesced continuous controls (CC 7, CC 11, PitchBend) lock-free before critical queue
    for (int ch = 0; ch < 16; ++ch) {
        const int v7 = coalescedCc7_[static_cast<std::size_t>(ch)].exchange(-1, std::memory_order_acquire);
        if (v7 >= 0) tsf_channel_midi_control(tsf_, ch, 7, v7);
        const int v11 = coalescedCc11_[static_cast<std::size_t>(ch)].exchange(-1, std::memory_order_acquire);
        if (v11 >= 0) tsf_channel_midi_control(tsf_, ch, 11, v11);
        const int pb = coalescedPitch_[static_cast<std::size_t>(ch)].exchange(-1, std::memory_order_acquire);
        if (pb >= 0) tsf_channel_set_pitchwheel(tsf_, ch, pb);
    }

    // Drain lock-free command queue on the audio thread before rendering
    Sf2Command cmd;
    while (cmdQueue_.tryPop(cmd)) {
        switch (cmd.type) {
            case Sf2CmdType::SelectPreset:
                tsf_channel_set_presetindex(tsf_, cmd.channel, cmd.param1);
                break;
            case Sf2CmdType::NoteOn:
                tsf_channel_note_on(tsf_, cmd.channel, cmd.param1, cmd.vel);
                break;
            case Sf2CmdType::NoteOff:
                tsf_channel_note_off(tsf_, cmd.channel, cmd.param1);
                break;
            case Sf2CmdType::ControlChange:
                tsf_channel_midi_control(tsf_, cmd.channel, cmd.param1, cmd.param2);
                break;
            case Sf2CmdType::PitchBend:
                tsf_channel_set_pitchwheel(tsf_, cmd.channel, cmd.param1);
                break;
        }
    }

    if (activePresetIndex_.load(std::memory_order_acquire) < 0) {
        std::memset(outputBuffer, 0, static_cast<std::size_t>(frameCount) * channels * sizeof(float));
        return;
    }
    tsf_render_float(tsf_, outputBuffer, static_cast<int>(frameCount), 0);
}

} // namespace prosound::audio
