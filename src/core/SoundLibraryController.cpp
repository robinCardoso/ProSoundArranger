#include "core/SoundLibraryController.hpp"
#include "core/CatalogPersistence.hpp"

#include <algorithm>
#include <filesystem>
#include <thread>

namespace prosound::core {

SoundLibraryController::SoundLibraryController(audio::AudioEngine* audioEngine, std::uint32_t sampleRate)
    : audioEngine_(audioEngine)
    , bankManager_(sampleRate) {
    if (audioEngine_) {
        audioEngine_->setSoundSource(&bankManager_);
    }
}

SoundLibraryController::~SoundLibraryController() {
    if (audioEngine_) {
        audioEngine_->setSoundSource(nullptr);
    }
}

std::string SoundLibraryController::extractFileName(const std::string& path) {
    const auto pos = path.find_last_of("/\\");
    return (pos == std::string::npos) ? path : path.substr(pos + 1);
}

bool SoundLibraryController::importLibrarySync(const std::string& filePath, int targetUserIndex, int priority) {
    if (filePath.empty() || targetUserIndex < 0 || targetUserIndex >= 10) {
        return false;
    }

    if (!bankManager_.addLibrary(filePath, filePath, priority)) {
        return false;
    }

    auto src = bankManager_.getSource(filePath);
    const auto patches = src ? src->listPatches() : std::vector<SoundPatchEntry>{};

    std::lock_guard<std::mutex> lock(mutex_);
    for (auto patch : patches) {
        patch.libraryPath = filePath;
        const std::size_t fam = SoundCatalog::classifyGmFamily(patch, true);
        catalog_.addPatchToUserFamily(static_cast<std::size_t>(targetUserIndex), fam, patch);
    }

    LoadedPackMeta meta{
        filePath,
        extractFileName(filePath),
        targetUserIndex,
        static_cast<int>(patches.size()),
        priority,
        true
    };

    auto it = std::find_if(loadedPacks_.begin(), loadedPacks_.end(),
        [&](const LoadedPackMeta& m) { return m.libraryId == filePath; });
    if (it != loadedPacks_.end()) {
        *it = std::move(meta);
    } else {
        loadedPacks_.push_back(std::move(meta));
    }

    if (!persistencePath_.empty()) {
        std::vector<PersistedPackMeta> toSave;
        for (const auto& p : loadedPacks_) {
            toSave.push_back(PersistedPackMeta{p.libraryId, p.displayName, p.targetUserIndex, p.presetCount, p.priority});
        }
        CatalogPersistence::saveControllerState(catalog_, toSave, QString::fromStdString(persistencePath_));
    }

    return true;
}

void SoundLibraryController::importLibraryAsync(const std::string& filePath,
                                                int targetUserIndex,
                                                std::function<void(bool ok, std::size_t presetCount)> onComplete) {
    std::thread([this, filePath, targetUserIndex, cb = std::move(onComplete)]() {
        const bool ok = importLibrarySync(filePath, targetUserIndex, 10);
        std::size_t count = 0;
        if (ok) {
            if (auto src = bankManager_.getSource(filePath)) {
                count = src->listPatches().size();
            }
        }
        if (cb) {
            cb(ok, count);
        }
    }).detach();
}

bool SoundLibraryController::removeLibrary(const std::string& libraryId) {
    if (!bankManager_.removeLibrary(libraryId)) {
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    loadedPacks_.erase(
        std::remove_if(loadedPacks_.begin(), loadedPacks_.end(),
            [&](const LoadedPackMeta& m) { return m.libraryId == libraryId; }),
        loadedPacks_.end());
    if (!persistencePath_.empty()) {
        std::vector<PersistedPackMeta> toSave;
        for (const auto& p : loadedPacks_) {
            toSave.push_back(PersistedPackMeta{p.libraryId, p.displayName, p.targetUserIndex, p.presetCount, p.priority});
        }
        CatalogPersistence::saveControllerState(catalog_, toSave, QString::fromStdString(persistencePath_));
    }
    return true;
}

bool SoundLibraryController::moveLibraryPriority(const std::string& libraryId, int delta) {
    int newPriority = 0;
    bool found = false;
    for (const auto& lib : bankManager_.listLibraries()) {
        if (lib.libraryId == libraryId) {
            newPriority = lib.priority + delta;
            found = true;
            break;
        }
    }
    if (!found || !bankManager_.setPriority(libraryId, newPriority)) {
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& meta : loadedPacks_) {
        if (meta.libraryId == libraryId) {
            meta.priority = newPriority;
            break;
        }
    }
    if (!persistencePath_.empty()) {
        std::vector<PersistedPackMeta> toSave;
        for (const auto& p : loadedPacks_) {
            toSave.push_back(PersistedPackMeta{p.libraryId, p.displayName, p.targetUserIndex, p.presetCount, p.priority});
        }
        CatalogPersistence::saveControllerState(catalog_, toSave, QString::fromStdString(persistencePath_));
    }
    return true;
}

bool SoundLibraryController::assignSlot(int userIdx, int familyIdx, int slotIdx, const SoundPatchEntry& entry) {
    if (userIdx < 0 || familyIdx < 0 || slotIdx < 0) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    const bool ok = catalog_.setUserFamilyPatch(
        static_cast<std::size_t>(userIdx),
        static_cast<std::size_t>(familyIdx),
        static_cast<std::size_t>(slotIdx),
        entry);
    if (ok && !persistencePath_.empty()) {
        std::vector<PersistedPackMeta> toSave;
        for (const auto& p : loadedPacks_) {
            toSave.push_back(PersistedPackMeta{p.libraryId, p.displayName, p.targetUserIndex, p.presetCount, p.priority});
        }
        CatalogPersistence::saveControllerState(catalog_, toSave, QString::fromStdString(persistencePath_));
    }
    return ok;
}

bool SoundLibraryController::selectSlot(int userIdx, int familyIdx, int slotIdx) {
    if (userIdx < 0 || familyIdx < 0 || slotIdx < 0) return false;
    SoundPatchEntry chosen;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto& patches = catalog_.getUserFamilyPatches(
            static_cast<std::size_t>(userIdx),
            static_cast<std::size_t>(familyIdx));
        if (static_cast<std::size_t>(slotIdx) >= patches.size()) {
            return false;
        }
        chosen = patches[static_cast<std::size_t>(slotIdx)];
    }
    if (!chosen.isHardwareKorg &&
        operationMode_ == midi::OperationMode::LiveShow &&
        chosen.trustStatus != midi::MappingTrustStatus::Verified) {
        return false;
    }

    // Política passou. Tenta carregar no engine; um preset apenas-metadados
    // (sem libraryPath, ex.: Draft criado manualmente) é aceito como seleção.
    const bool loaded = bankManager_.selectPatch(chosen.libraryPath, chosen.address);
    return loaded || chosen.libraryPath.empty();
}

std::vector<SoundPatchEntry> SoundLibraryController::getSlotList(int userIdx, int familyIdx) const {
    if (userIdx < 0 || familyIdx < 0) return {};
    std::lock_guard<std::mutex> lock(mutex_);
    return catalog_.getUserFamilyPatches(
        static_cast<std::size_t>(userIdx),
        static_cast<std::size_t>(familyIdx));
}

std::vector<LoadedPackMeta> SoundLibraryController::listLoadedPacks() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return loadedPacks_;
}

std::vector<SoundPatchEntry> SoundLibraryController::listLibraryPatches(const std::string& libraryId) const {
    auto src = bankManager_.getSource(libraryId);
    if (src) {
        auto patches = src->listPatches();
        for (auto& p : patches) {
            p.libraryPath = libraryId;
        }
        return patches;
    }
    // Fallback: catálogo de hardware/packs importados (ex.: .ins de teclado Korg)
    // cujo source ainda não foi materializado no SoundBankManager.
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<SoundPatchEntry> out;
    for (const auto& p : catalog_.hardwarePresets()) {
        if (p.libraryPath == libraryId) {
            out.push_back(p);
        }
    }
    return out;
}

void SoundLibraryController::noteOn(int channel, int key, float velocity) noexcept {
    bankManager_.noteOn(channel, key, velocity);
}

void SoundLibraryController::noteOff(int channel, int key) noexcept {
    bankManager_.noteOff(channel, key);
}

void SoundLibraryController::controlChange(int channel, int controller, int value) noexcept {
    if (channel >= 0 && channel < 16 && (controller == 0 || controller == 32)) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (controller == 0) channelAddrs_[static_cast<std::size_t>(channel)].msb = static_cast<std::uint8_t>(value);
        else channelAddrs_[static_cast<std::size_t>(channel)].lsb = static_cast<std::uint8_t>(value);
    }
    bankManager_.controlChange(channel, controller, value);
}

void SoundLibraryController::pitchBend(int channel, int value14Bit) noexcept {
    bankManager_.pitchBend(channel, value14Bit);
}

MidiAddress SoundLibraryController::resolveMidiAddress(int channel, MidiAddress address) noexcept {
    if (channel == 9 && (address.msb == 0 || address.msb >= 120)) {
        address.msb = 1;
        address.lsb = 0;
    }
    return address;
}

bool SoundLibraryController::selectPatchOnChannel(int channel, const MidiAddress& address) {
    if (channel < 0 || channel >= 16) return false;
    MidiAddress resolved = address;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        channelAddrs_[static_cast<std::size_t>(channel)].program = address.program;
        resolved = resolveMidiAddress(channel, channelAddrs_[static_cast<std::size_t>(channel)]);
        channelAddrs_[static_cast<std::size_t>(channel)] = resolved;
        channelHasProgram_[static_cast<std::size_t>(channel)] = true;
    }
    return bankManager_.selectPatchOnChannel(channel, resolved);
}

void SoundLibraryController::initMidiPlayerChannels() {
    selectPatchOnChannel(9, MidiAddress{1, 0, 0});
}

std::string SoundLibraryController::channelPresetName(int channel) const {
    if (channel < 0 || channel >= 16) return {};
    MidiAddress addr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!channelHasProgram_[static_cast<std::size_t>(channel)]) return {};
        addr = channelAddrs_[static_cast<std::size_t>(channel)];
    }
    const std::string name = bankManager_.presetNameForAddress(addr);
    return name.empty() ? "Não encontrado" : name;
}

void SoundLibraryController::setPreferredSf2Backend(audio::Sf2Backend backend) {
    if (bankManager_.preferredBackend() == backend) return;
    bankManager_.setPreferredBackend(backend);

    std::vector<LoadedPackMeta> packsCopy;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        packsCopy = loadedPacks_;
    }
    for (auto& p : packsCopy) {
        p.available = bankManager_.addLibrary(p.libraryId, p.libraryId, p.priority);
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        loadedPacks_ = std::move(packsCopy);
    }
}

void SoundLibraryController::setMidiChannelVolume(int channel, int value0To127) {
    bankManager_.setMidiChannelVolume(channel, value0To127);
}

void SoundLibraryController::setMidiChannelMute(int channel, bool muted) {
    bankManager_.setMidiChannelMute(channel, muted);
}

void SoundLibraryController::setMidiChannelSolo(int channel, bool soloed) {
    bankManager_.setMidiChannelSolo(channel, soloed);
}

std::string SoundLibraryController::presetNameForAddress(const MidiAddress& address) const {
    return bankManager_.presetNameForAddress(address);
}

void SoundLibraryController::setPersistencePath(const std::string& jsonPath) {
    std::lock_guard<std::mutex> lock(mutex_);
    persistencePath_ = jsonPath;
}

bool SoundLibraryController::saveState() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (persistencePath_.empty()) return false;
    std::vector<PersistedPackMeta> toSave;
    toSave.reserve(loadedPacks_.size());
    for (const auto& p : loadedPacks_) {
        toSave.push_back(PersistedPackMeta{p.libraryId, p.displayName, p.targetUserIndex, p.presetCount, p.priority, p.isHardwareKorg});
    }
    return CatalogPersistence::saveControllerState(catalog_, toSave, QString::fromStdString(persistencePath_));
}

bool SoundLibraryController::loadState() {
    std::string path;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        path = persistencePath_;
    }
    if (path.empty()) return false;

    SoundCatalog loadedCatalog;
    std::vector<PersistedPackMeta> persistedPacks;
    if (!CatalogPersistence::loadControllerState(loadedCatalog, persistedPacks, QString::fromStdString(path))) {
        return false;
    }

    std::vector<LoadedPackMeta> restoredPacks;
    restoredPacks.reserve(persistedPacks.size());
    for (const auto& p : persistedPacks) {
        const bool avail = p.isHardwareKorg ? true : bankManager_.addLibrary(p.libraryId, p.libraryId, p.priority);
        restoredPacks.push_back(LoadedPackMeta{
            p.libraryId,
            p.displayName,
            p.targetUserIndex,
            p.presetCount,
            p.priority,
            avail,
            p.isHardwareKorg
        });
    }

    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& existing : catalog_.hardwarePresets()) {
        if (existing.libraryPath.find("korg_pa_factory.json") != std::string::npos) {
            loadedCatalog.addHardwarePreset(existing);
        }
    }
    catalog_ = std::move(loadedCatalog);
    loadedPacks_ = std::move(restoredPacks);
    return true;
}

bool SoundLibraryController::loadHardwareCatalogJson(const std::string& jsonPath) {
    std::lock_guard<std::mutex> lock(mutex_);
    return catalog_.loadHardwareCatalogJson(jsonPath);
}

std::size_t SoundLibraryController::importHardwareCatalogCsv(const std::string& csvPath) {
    std::size_t count = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        count = catalog_.importHardwareCatalogCsv(csvPath);
    }
    if (count > 0) saveState();
    return count;
}

std::size_t SoundLibraryController::importHardwareCatalogIns(const std::string& insPath) {
    std::size_t count = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        count = catalog_.importHardwareCatalogIns(insPath);
    }
    if (count > 0) saveState();
    return count;
}

void SoundLibraryController::addHardwarePreset(const SoundPatchEntry& entry) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        catalog_.addHardwarePreset(entry);
    }
    saveState();
}

bool SoundLibraryController::importKorgCatalogToUserBank(const std::string& filePath, int targetUserIndex, int priority) {
    if (filePath.empty() || targetUserIndex < 0 || targetUserIndex >= 10) return false;

    std::error_code ec;
    const std::filesystem::path src(filePath);
    if (!std::filesystem::exists(src, ec)) return false;

    const std::filesystem::path destDir =
        std::filesystem::current_path(ec) / "imports" / ("user_" + std::to_string(targetUserIndex + 1));
    std::filesystem::create_directories(destDir, ec);
    if (ec) return false;

    const std::filesystem::path dest = destDir / src.filename();
    if (std::filesystem::weakly_canonical(src, ec) != std::filesystem::weakly_canonical(dest, ec)) {
        std::filesystem::copy_file(src, dest, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) return false;
    }
    const std::string internalPath = dest.string();

    SoundCatalog tmp;
    std::size_t count = 0;
    if (internalPath.size() >= 4 && internalPath.compare(internalPath.size() - 4, 4, ".ins") == 0) {
        count = tmp.importHardwareCatalogIns(internalPath);
    } else if (internalPath.size() >= 5 && internalPath.compare(internalPath.size() - 5, 5, ".json") == 0) {
        if (tmp.loadHardwareCatalogJson(internalPath)) count = tmp.hardwarePresets().size();
    } else {
        count = tmp.importHardwareCatalogCsv(internalPath);
    }
    if (count == 0) return false;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto entry : tmp.hardwarePresets()) {
            entry.libraryPath = internalPath;
            entry.priority = priority;
            entry.trustStatus = midi::MappingTrustStatus::Draft;
            catalog_.addHardwarePreset(entry);
            const std::size_t fam = entry.isDrumKit ? 14 : SoundCatalog::classifyGmFamily(entry, true);
            catalog_.addPatchToUserFamily(static_cast<std::size_t>(targetUserIndex), fam, entry);
        }
        loadedPacks_.erase(
            std::remove_if(loadedPacks_.begin(), loadedPacks_.end(),
                           [&internalPath](const LoadedPackMeta& m) { return m.libraryId == internalPath; }),
            loadedPacks_.end());
        loadedPacks_.push_back(LoadedPackMeta{
            internalPath,
            extractFileName(internalPath) + " [Korg]",
            targetUserIndex,
            static_cast<int>(count),
            priority,
            true,
            true
        });
    }
    saveState();
    return true;
}

bool SoundLibraryController::renameSlot(int userIdx, int familyIdx, int slotIdx, const std::string& newName) {
    bool ok = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ok = catalog_.renameUserFamilyPatch(
            static_cast<std::size_t>(userIdx),
            static_cast<std::size_t>(familyIdx),
            static_cast<std::size_t>(slotIdx),
            newName);
    }
    if (ok) saveState();
    return ok;
}

bool SoundLibraryController::removeSlot(int userIdx, int familyIdx, int slotIdx) {
    bool ok = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ok = catalog_.removeUserFamilyPatch(
            static_cast<std::size_t>(userIdx),
            static_cast<std::size_t>(familyIdx),
            static_cast<std::size_t>(slotIdx));
    }
    if (ok) saveState();
    return ok;
}

std::vector<SoundPatchEntry> SoundLibraryController::listHardwarePresets() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return catalog_.hardwarePresets();
}

} // namespace prosound::core
