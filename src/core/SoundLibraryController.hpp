#pragma once

#include "audio/AudioEngine.hpp"
#include "audio/SoundBankManager.hpp"
#include "core/SoundCatalog.hpp"
#include "midi/MidiSecurityTypes.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace prosound::core {

struct LoadedPackMeta {
    std::string libraryId;
    std::string displayName;
    int targetUserIndex{0};
    int presetCount{0};
    int priority{10};
    bool available{true};
    bool isHardwareKorg{false};
};

/// Application-level controller coordinating SoundBankManager, SoundCatalog,
/// and AudioEngine patch/note routing without depending on UI widgets.
class SoundLibraryController {
public:
    explicit SoundLibraryController(audio::AudioEngine* audioEngine = nullptr,
                                    std::uint32_t sampleRate = 48000);
    ~SoundLibraryController();

    bool importLibrarySync(const std::string& filePath, int targetUserIndex, int priority = 10);
    bool importKorgCatalogToUserBank(const std::string& filePath, int targetUserIndex, int priority = 10);
    void importLibraryAsync(const std::string& filePath,
                            int targetUserIndex,
                            std::function<void(bool ok, std::size_t presetCount)> onComplete);

    void setPersistencePath(const std::string& jsonPath);
    bool saveState() const;
    bool loadState();

    bool removeLibrary(const std::string& libraryId);
    bool moveLibraryPriority(const std::string& libraryId, int delta);

    bool assignSlot(int userIdx, int familyIdx, int slotIdx, const SoundPatchEntry& entry);
    bool renameSlot(int userIdx, int familyIdx, int slotIdx, const std::string& newName);
    bool removeSlot(int userIdx, int familyIdx, int slotIdx);
    bool selectSlot(int userIdx, int familyIdx, int slotIdx);
    void setOperationMode(midi::OperationMode mode) noexcept { operationMode_ = mode; }
    midi::OperationMode operationMode() const noexcept { return operationMode_; }

    std::vector<SoundPatchEntry> getSlotList(int userIdx, int familyIdx) const;
    std::vector<LoadedPackMeta> listLoadedPacks() const;
    std::vector<SoundPatchEntry> listLibraryPatches(const std::string& libraryId) const;
    bool loadHardwareCatalogJson(const std::string& jsonPath);
    std::size_t importHardwareCatalogCsv(const std::string& csvPath);
    std::size_t importHardwareCatalogIns(const std::string& insPath);
    void addHardwarePreset(const SoundPatchEntry& entry);
    std::vector<SoundPatchEntry> listHardwarePresets() const;

    void noteOn(int channel, int key, float velocity) noexcept;
    void noteOff(int channel, int key) noexcept;
    void controlChange(int channel, int controller, int value) noexcept;
    void pitchBend(int channel, int value14Bit) noexcept;
    bool selectPatchOnChannel(int channel, const MidiAddress& address);

    void setMidiChannelVolume(int channel, int value0To127);
    void setMidiChannelMute(int channel, bool muted);
    void setMidiChannelSolo(int channel, bool soloed);
    std::string presetNameForAddress(const MidiAddress& address) const;

    static MidiAddress resolveMidiAddress(int channel, MidiAddress address) noexcept;
    void initMidiPlayerChannels();
    std::string channelPresetName(int channel) const;

    void setPreferredSf2Backend(audio::Sf2Backend backend);
    audio::Sf2Backend preferredSf2Backend() const noexcept { return bankManager_.preferredBackend(); }
    static bool isFluidSynthAvailable() noexcept { return audio::SoundBankManager::isFluidSynthAvailable(); }

private:
    static std::string extractFileName(const std::string& path);

    audio::AudioEngine* audioEngine_{nullptr};
    mutable std::mutex mutex_;
    SoundCatalog catalog_;
    midi::OperationMode operationMode_{midi::OperationMode::LiveShow};
    audio::SoundBankManager bankManager_;
    std::vector<LoadedPackMeta> loadedPacks_;
    std::string persistencePath_;
    std::array<MidiAddress, 16> channelAddrs_{};
    std::array<bool, 16> channelHasProgram_{};
};

} // namespace prosound::core
