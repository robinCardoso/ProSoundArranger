#include "audio/SoundBankManager.hpp"
#include "audio/SoundFontSource.hpp"
#if defined(PROSOUND_HAVE_FLUIDSYNTH)
#include "audio/FluidSynthSource.hpp"
#endif

#include <algorithm>
#include <atomic>
#include <cstring>

namespace prosound::audio {

SoundBankManager::SoundBankManager(std::uint32_t sampleRate)
    : sampleRate_(sampleRate)
    , snapshot_(std::make_shared<const Snapshot>()) {
    mixScratch_.resize(4096, 0.0f);
}

bool SoundBankManager::isFluidSynthAvailable() noexcept {
#if defined(PROSOUND_HAVE_FLUIDSYNTH)
    return true;
#else
    return false;
#endif
}

bool SoundBankManager::addLibrary(const std::string& libraryId, const std::string& path, int priority) {
    if (libraryId.empty() || path.empty()) return false;

    std::shared_ptr<ISoundSource> src;
#if defined(PROSOUND_HAVE_FLUIDSYNTH)
    if (preferredBackend_ == Sf2Backend::FluidSynth) {
        src = std::make_shared<FluidSynthSource>(sampleRate_);
    } else
#endif
    {
        src = std::make_shared<SoundFontSource>(sampleRate_);
    }

    if (!src->loadLibrary(path)) {
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::find_if(libraries_.begin(), libraries_.end(),
        [&](const ManagedLibrary& lib) { return lib.libraryId == libraryId; });

    ManagedLibrary entry{libraryId, path, priority, std::move(src)};
    if (it != libraries_.end()) {
        *it = std::move(entry);
    } else {
        libraries_.push_back(std::move(entry));
    }

    if (activeLibraryId_.empty()) {
        activeLibraryId_ = libraryId;
    }

    snapshot_.store(std::make_shared<const Snapshot>(libraries_), std::memory_order_release);
    return true;
}

bool SoundBankManager::removeLibrary(const std::string& libraryId) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto oldSize = libraries_.size();
    libraries_.erase(
        std::remove_if(libraries_.begin(), libraries_.end(),
            [&](const ManagedLibrary& lib) { return lib.libraryId == libraryId; }),
        libraries_.end());

    if (libraries_.size() == oldSize) return false;

    if (activeLibraryId_ == libraryId) {
        activeLibraryId_ = libraries_.empty() ? std::string{} : libraries_.front().libraryId;
    }

    snapshot_.store(std::make_shared<const Snapshot>(libraries_), std::memory_order_release);
    return true;
}

bool SoundBankManager::setPriority(const std::string& libraryId, int priority) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::find_if(libraries_.begin(), libraries_.end(),
        [&](const ManagedLibrary& lib) { return lib.libraryId == libraryId; });
    if (it == libraries_.end()) return false;

    it->priority = priority;
    snapshot_.store(std::make_shared<const Snapshot>(libraries_), std::memory_order_release);
    return true;
}

std::shared_ptr<ISoundSource> SoundBankManager::getSource(const std::string& libraryId) const {
    auto snap = snapshot_.load(std::memory_order_acquire);
    if (!snap) return nullptr;
    for (const auto& lib : *snap) {
        if (lib.libraryId == libraryId) return lib.source;
    }
    return nullptr;
}

std::vector<ManagedLibrary> SoundBankManager::listLibraries() const {
    auto snap = snapshot_.load(std::memory_order_acquire);
    return snap ? *snap : std::vector<ManagedLibrary>{};
}

std::size_t SoundBankManager::libraryCount() const {
    auto snap = snapshot_.load(std::memory_order_acquire);
    return snap ? snap->size() : 0;
}

std::vector<core::SoundPatchEntry> SoundBankManager::listPatches() const {
    std::vector<core::SoundPatchEntry> all;
    auto snap = snapshot_.load(std::memory_order_acquire);
    if (!snap) return all;
    for (const auto& lib : *snap) {
        if (!lib.source) continue;
        for (auto p : lib.source->listPatches()) {
            p.libraryPath = lib.libraryId;
            all.push_back(std::move(p));
        }
    }
    return all;
}

bool SoundBankManager::selectPatch(const core::MidiAddress& address) {
    const std::string activeId = activeLibraryId();
    if (!activeId.empty() && selectPatch(activeId, address)) {
        return true;
    }
    auto snap = snapshot_.load(std::memory_order_acquire);
    if (!snap) return false;
    for (const auto& lib : *snap) {
        if (lib.source && lib.source->selectPatch(address)) {
            std::lock_guard<std::mutex> lock(mutex_);
            activeLibraryId_ = lib.libraryId;
            return true;
        }
    }
    return false;
}

void SoundBankManager::unload() {
    std::lock_guard<std::mutex> lock(mutex_);
    libraries_.clear();
    activeLibraryId_.clear();
    snapshot_.store(std::make_shared<const Snapshot>(), std::memory_order_release);
}

bool SoundBankManager::selectPatch(const std::string& libraryId, const core::MidiAddress& address) {
    auto src = getSource(libraryId);
    if (!src) return false;
    if (!src->selectPatch(address)) return false;

    std::lock_guard<std::mutex> lock(mutex_);
    activeLibraryId_ = libraryId;
    return true;
}

std::string SoundBankManager::activeLibraryId() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return activeLibraryId_;
}

void SoundBankManager::noteOn(int channel, int key, float velocity) noexcept {
    auto snap = snapshot_.load(std::memory_order_acquire);
    if (!snap || snap->empty()) return;

    std::string activeId;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        activeId = activeLibraryId_;
    }

    for (const auto& lib : *snap) {
        if (lib.libraryId == activeId && lib.source) {
            lib.source->noteOn(channel, key, velocity);
            return;
        }
    }
}

void SoundBankManager::noteOff(int channel, int key) noexcept {
    auto snap = snapshot_.load(std::memory_order_acquire);
    if (!snap) return;

    for (const auto& lib : *snap) {
        if (lib.source) {
            lib.source->noteOff(channel, key);
        }
    }
}

void SoundBankManager::controlChange(int channel, int controller, int value) noexcept {
    auto snap = snapshot_.load(std::memory_order_acquire);
    if (!snap) return;

    if (controller == 123) { // All Notes Off -> all sources
        for (const auto& lib : *snap) {
            if (lib.source) lib.source->controlChange(channel, controller, value);
        }
        return;
    }

    const std::string activeId = activeLibraryId();
    for (const auto& lib : *snap) {
        if (lib.libraryId == activeId && lib.source) {
            lib.source->controlChange(channel, controller, value);
            return;
        }
    }
}

void SoundBankManager::pitchBend(int channel, int value14Bit) noexcept {
    auto snap = snapshot_.load(std::memory_order_acquire);
    if (!snap) return;
    const std::string activeId = activeLibraryId();
    for (const auto& lib : *snap) {
        if (lib.libraryId == activeId && lib.source) {
            lib.source->pitchBend(channel, value14Bit);
            return;
        }
    }
}

bool SoundBankManager::selectPatchOnChannel(int channel, const core::MidiAddress& address) {
    auto snap = snapshot_.load(std::memory_order_acquire);
    if (!snap) return false;
    const std::string activeId = activeLibraryId();
    for (const auto& lib : *snap) {
        if (lib.libraryId == activeId && lib.source) {
            return lib.source->selectPatchOnChannel(channel, address);
        }
    }
    return false;
}

void SoundBankManager::setMidiChannelVolume(int channel, int value0To127) {
    auto snap = snapshot_.load(std::memory_order_acquire);
    if (!snap) return;
    for (const auto& lib : *snap) {
        if (lib.source) lib.source->setChannelVolume(channel, value0To127);
    }
}

void SoundBankManager::setMidiChannelMute(int channel, bool muted) {
    auto snap = snapshot_.load(std::memory_order_acquire);
    if (!snap) return;
    for (const auto& lib : *snap) {
        if (lib.source) lib.source->setChannelMute(channel, muted);
    }
}

void SoundBankManager::setMidiChannelSolo(int channel, bool soloed) {
    auto snap = snapshot_.load(std::memory_order_acquire);
    if (!snap) return;
    for (const auto& lib : *snap) {
        if (lib.source) lib.source->setChannelSolo(channel, soloed);
    }
}

std::string SoundBankManager::presetNameForAddress(const core::MidiAddress& address) const {
    auto snap = snapshot_.load(std::memory_order_acquire);
    if (!snap) return {};
    const std::string activeId = activeLibraryId();
    for (const auto& lib : *snap) {
        if (lib.libraryId == activeId && lib.source) {
            return lib.source->presetNameForAddress(address);
        }
    }
    return {};
}

void SoundBankManager::renderAudio(float* outputBuffer, std::uint32_t frameCount, std::uint32_t channels) noexcept {
    if (!outputBuffer || frameCount == 0 || channels == 0) return;

    const std::size_t totalSamples = static_cast<std::size_t>(frameCount) * channels;
    std::memset(outputBuffer, 0, totalSamples * sizeof(float));

    auto snap = snapshot_.load(std::memory_order_acquire);
    if (!snap || snap->empty()) return;

    if (mixScratch_.size() < totalSamples) {
        mixScratch_.resize(totalSamples, 0.0f);
    }

    for (const auto& lib : *snap) {
        if (!lib.source) continue;
        lib.source->renderAudio(mixScratch_.data(), frameCount, channels);
        for (std::size_t i = 0; i < totalSamples; ++i) {
            outputBuffer[i] += mixScratch_[i];
        }
    }
}

} // namespace prosound::audio
