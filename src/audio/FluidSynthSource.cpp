#include "audio/FluidSynthSource.hpp"

#include <fluidsynth.h>

#include <algorithm>
#include <cstring>

namespace prosound::audio {

FluidSynthSource::FluidSynthSource(std::uint32_t sampleRate)
    : sampleRate_(sampleRate) {
    for (auto& a : coalescedCc7_) a.store(-1, std::memory_order_relaxed);
    for (auto& a : coalescedCc11_) a.store(-1, std::memory_order_relaxed);
    for (auto& a : coalescedPitch_) a.store(-1, std::memory_order_relaxed);
}

FluidSynthSource::~FluidSynthSource() {
    unload();
}

bool FluidSynthSource::loadLibrary(const std::string& path) {
    unload();
    if (path.empty()) return false;

    fluid_settings_t* newSettings = new_fluid_settings();
    if (!newSettings) return false;
    fluid_settings_setnum(newSettings, "synth.sample-rate", static_cast<double>(sampleRate_));
    fluid_settings_setint(newSettings, "synth.reverb.active", 1);
    fluid_settings_setint(newSettings, "synth.chorus.active", 1);

    fluid_synth_t* newSynth = new_fluid_synth(newSettings);
    if (!newSynth) {
        delete_fluid_settings(newSettings);
        return false;
    }

    const int sfId = fluid_synth_sfload(newSynth, path.c_str(), 1);
    if (sfId == FLUID_FAILED) {
        delete_fluid_synth(newSynth);
        delete_fluid_settings(newSettings);
        return false;
    }

    fluid_synth_set_interp_method(newSynth, -1, FLUID_INTERP_7THORDER);

    std::vector<core::SoundPatchEntry> loadedPatches;
    if (fluid_sfont_t* sf = fluid_synth_get_sfont_by_id(newSynth, sfId)) {
        fluid_sfont_iteration_start(sf);
        while (fluid_preset_t* preset = fluid_sfont_iteration_next(sf)) {
            const int bank = fluid_preset_get_banknum(preset);
            const int prog = fluid_preset_get_num(preset);
            const char* name = fluid_preset_get_name(preset);
            core::SoundPatchEntry entry;
            entry.name = name ? name : "Unnamed";
            entry.engineId = "fluidsynth";
            entry.libraryPath = path;
            entry.address.msb = static_cast<std::uint8_t>((bank >> 7) & 0x7F);
            entry.address.lsb = static_cast<std::uint8_t>(bank & 0x7F);
            entry.address.program = static_cast<std::uint8_t>(prog & 0x7F);
            loadedPatches.push_back(std::move(entry));
        }
    }

    settings_ = newSettings;
    synth_ = newSynth;
    sfontId_ = sfId;
    libraryPath_ = path;
    patches_ = std::move(loadedPatches);

    for (int ch = 0; ch < 16; ++ch) {
        lastSentVolume_[static_cast<std::size_t>(ch)] = -1;
    }
    applyChannelMixerState();
    return true;
}

void FluidSynthSource::unload() {
    patches_.clear();
    libraryPath_.clear();
    sfontId_ = -1;
    if (synth_) {
        delete_fluid_synth(synth_);
        synth_ = nullptr;
    }
    if (settings_) {
        delete_fluid_settings(settings_);
        settings_ = nullptr;
    }
}

std::vector<core::SoundPatchEntry> FluidSynthSource::listPatches() const {
    return patches_;
}

bool FluidSynthSource::enqueueCritical(const Cmd& cmd) noexcept {
    std::lock_guard<std::mutex> lock(producerMutex_);
    if (!cmdQueue_.tryPush(cmd)) {
        droppedCommands_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    return true;
}

bool FluidSynthSource::selectPatch(const core::MidiAddress& address) {
    return selectPatchOnChannel(0, address);
}

bool FluidSynthSource::selectPatchOnChannel(int channel, const core::MidiAddress& address) {
    if (!synth_ || sfontId_ < 0 || channel < 0 || channel >= 16) return false;
    for (const auto& p : patches_) {
        if (p.address == address) {
            const int bank = (static_cast<int>(address.msb) << 7) | static_cast<int>(address.lsb);
            enqueueCritical(Cmd{CmdType::SelectPreset, channel, bank, static_cast<int>(address.program)});
            return true;
        }
    }
    return false;
}

void FluidSynthSource::noteOn(int channel, int key, float velocity) noexcept {
    if (!synth_ || channel < 0 || channel >= 16) return;
    const int vel7 = std::clamp(static_cast<int>(velocity * 127.0f + 0.5f), 0, 127);
    if (vel7 == 0) {
        noteOff(channel, key);
        return;
    }
    enqueueCritical(Cmd{CmdType::NoteOn, channel, key, vel7});
}

void FluidSynthSource::noteOff(int channel, int key) noexcept {
    if (!synth_ || channel < 0 || channel >= 16) return;
    enqueueCritical(Cmd{CmdType::NoteOff, channel, key, 0});
}

void FluidSynthSource::controlChange(int channel, int controller, int value) noexcept {
    if (!synth_ || channel < 0 || channel >= 16) return;
    if (controller == 7) {
        midiChannelVolume_[static_cast<std::size_t>(channel)] = std::clamp(value, 0, 127);
        applyChannelMixerState();
        return;
    }
    if (controller == 11) {
        coalescedCc11_[static_cast<std::size_t>(channel)].store(std::clamp(value, 0, 127), std::memory_order_release);
        return;
    }
    enqueueCritical(Cmd{CmdType::ControlChange, channel, controller, std::clamp(value, 0, 127)});
    if (controller == 121) {
        midiChannelVolume_[static_cast<std::size_t>(channel)] = 127;
        lastSentVolume_[static_cast<std::size_t>(channel)] = -1;
        applyChannelMixerState();
    }
}

void FluidSynthSource::pitchBend(int channel, int value14Bit) noexcept {
    if (!synth_ || channel < 0 || channel >= 16) return;
    coalescedPitch_[static_cast<std::size_t>(channel)].store(std::clamp(value14Bit, 0, 16383), std::memory_order_release);
}

void FluidSynthSource::setChannelVolume(int channel, int value0To127) {
    if (channel < 0 || channel >= 16) return;
    const std::size_t idx = static_cast<std::size_t>(channel);
    channelVolume_[idx] = std::clamp(value0To127, 0, 127);
    midiChannelVolume_[idx] = 127;
    applyChannelMixerState();
}

void FluidSynthSource::setChannelMute(int channel, bool muted) {
    if (channel < 0 || channel >= 16) return;
    channelMuted_[static_cast<std::size_t>(channel)] = muted;
    applyChannelMixerState();
}

void FluidSynthSource::setChannelSolo(int channel, bool soloed) {
    if (channel < 0 || channel >= 16) return;
    channelSoloed_[static_cast<std::size_t>(channel)] = soloed;
    applyChannelMixerState();
}

int FluidSynthSource::effectiveChannelVolume(int channel) const {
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

void FluidSynthSource::applyChannelMixerState() {
    if (!synth_) return;
    for (int ch = 0; ch < 16; ++ch) {
        const int eff = effectiveChannelVolume(ch);
        if (eff != lastSentVolume_[static_cast<std::size_t>(ch)]) {
            lastSentVolume_[static_cast<std::size_t>(ch)] = eff;
            coalescedCc7_[static_cast<std::size_t>(ch)].store(eff, std::memory_order_release);
        }
    }
}

std::string FluidSynthSource::presetNameForAddress(const core::MidiAddress& address) const {
    for (const auto& p : patches_) {
        if (p.address == address) return p.name;
    }
    return {};
}

void FluidSynthSource::renderAudio(float* outputBuffer, std::uint32_t frameCount, std::uint32_t channels) noexcept {
    if (!outputBuffer || frameCount == 0 || channels == 0) return;
    if (!synth_ || sfontId_ < 0 || channels != 2) {
        std::memset(outputBuffer, 0, static_cast<std::size_t>(frameCount) * channels * sizeof(float));
        return;
    }

    for (int ch = 0; ch < 16; ++ch) {
        const int v7 = coalescedCc7_[static_cast<std::size_t>(ch)].exchange(-1, std::memory_order_acquire);
        if (v7 >= 0) fluid_synth_cc(synth_, ch, 7, v7);
        const int v11 = coalescedCc11_[static_cast<std::size_t>(ch)].exchange(-1, std::memory_order_acquire);
        if (v11 >= 0) fluid_synth_cc(synth_, ch, 11, v11);
        const int pb = coalescedPitch_[static_cast<std::size_t>(ch)].exchange(-1, std::memory_order_acquire);
        if (pb >= 0) fluid_synth_pitch_bend(synth_, ch, pb);
    }

    Cmd cmd;
    while (cmdQueue_.tryPop(cmd)) {
        switch (cmd.type) {
            case CmdType::SelectPreset:
                fluid_synth_program_select(synth_, cmd.channel, sfontId_, static_cast<unsigned int>(cmd.param1), static_cast<unsigned int>(cmd.param2));
                break;
            case CmdType::NoteOn:
                fluid_synth_noteon(synth_, cmd.channel, cmd.param1, cmd.param2);
                break;
            case CmdType::NoteOff:
                fluid_synth_noteoff(synth_, cmd.channel, cmd.param1);
                break;
            case CmdType::ControlChange:
                fluid_synth_cc(synth_, cmd.channel, cmd.param1, cmd.param2);
                break;
        }
    }

    fluid_synth_write_float(synth_, static_cast<int>(frameCount), outputBuffer, 0, 2, outputBuffer, 1, 2);
}

} // namespace prosound::audio
