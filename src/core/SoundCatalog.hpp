#pragma once

#include "midi/MidiSecurityTypes.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace prosound::core {

/// Standard MIDI bank + program addressing (CC 0 = MSB, CC 32 = LSB, Program Change).
struct MidiAddress {
    std::uint8_t msb{0};
    std::uint8_t lsb{0};
    std::uint8_t program{0};

    bool operator==(const MidiAddress& other) const noexcept {
        return msb == other.msb && lsb == other.lsb && program == other.program;
    }
};

struct LibraryInfo {
    std::string id;
    std::string path;
    int priority{0};
    bool available{true};
};

struct SoundPatchEntry {
    MidiAddress address{};       // Original MIDI address (MSB:LSB:Program)
    std::string name;
    std::string engineId;        // e.g. "sf2", "sfz", "korg_pa", "test_tone"
    std::string libraryPath;     // Source library path
    int internalPresetIndex{-1}; // Preset index inside the source library
    int priority{0};             // Explicit conflict-resolution priority

    // Hardware Korg Pa700/Pa4X extension (compatible with existing SF2 presets)
    bool isHardwareKorg{false};
    bool isDrumKit{false};
    std::string category;
    midi::MappingTrustStatus trustStatus{midi::MappingTrustStatus::Draft};
};

struct BankMapping {
    std::string bankName;
    std::uint8_t msb{0};
    std::uint8_t lsb{0};
    std::array<std::optional<SoundPatchEntry>, 16> entries{};
};

/// Independent catalog & explicit MSB/LSB/Program mapping for Sound Browser.
/// Supports multiple libraries with deterministic priority-based conflict resolution.
class SoundCatalog {
public:
    static constexpr std::size_t kNumBanks = 16;
    static constexpr std::size_t kSlotsPerBank = 16;

    SoundCatalog();

    // Library registry & priority management
    void registerLibrary(const LibraryInfo& info);
    void removeLibrary(const std::string& libraryId);
    void setLibraryPriority(const std::string& libraryId, int priority);
    const std::vector<LibraryInfo>& libraries() const noexcept { return libraries_; }

    // Visual bank/slot organization (10 categories x 16 banks x 16 slots)
    static constexpr std::size_t kNumCategories = 10;

    void setBankAddress(std::size_t bankIndex, std::uint8_t msb, std::uint8_t lsb, const std::string& name = "");
    bool assignPatch(std::size_t bankIndex, std::size_t slotIndex, const SoundPatchEntry& entry);
    bool assignVisualPatch(std::size_t categoryIndex, std::size_t bankIndex, std::size_t slotIndex, const SoundPatchEntry& entry);
    bool movePatch(std::size_t fromBank, std::size_t fromSlot, std::size_t toBank, std::size_t toSlot);
    void clearSlot(std::size_t bankIndex, std::size_t slotIndex);

    std::optional<SoundPatchEntry> getSlot(std::size_t bankIndex, std::size_t slotIndex) const;
    std::optional<SoundPatchEntry> getVisualSlot(std::size_t categoryIndex, std::size_t bankIndex, std::size_t slotIndex) const;
    std::optional<SoundPatchEntry> findByMidiAddress(const MidiAddress& addr) const;

    /// Classifies a preset into 0..15 (16 instrument families) and appends to userFamilies_[userIdx][familyIdx].
    static std::size_t classifyGmFamily(const SoundPatchEntry& entry, bool isGmLibrary) noexcept;
    bool addPatchToUserFamily(std::size_t userIdx, std::size_t familyIdx, const SoundPatchEntry& entry);
    bool setUserFamilyPatch(std::size_t userIdx, std::size_t familyIdx, std::size_t slotIdx, const SoundPatchEntry& entry);
    bool renameUserFamilyPatch(std::size_t userIdx, std::size_t familyIdx, std::size_t slotIdx, const std::string& newName);
    bool removeUserFamilyPatch(std::size_t userIdx, std::size_t familyIdx, std::size_t slotIdx);
    const std::vector<SoundPatchEntry>& getUserFamilyPatches(std::size_t userIdx, std::size_t familyIdx) const;

    /// Deterministic conflict resolution by highest priority (independent of load order).
    /// On drum channel (e.g. MIDI ch 10), also checks MSB 120 / 128 drum kits.
    std::optional<SoundPatchEntry> resolveByMidiAddress(const MidiAddress& addr, bool isDrumChannel = false) const;

    const BankMapping& bank(std::size_t bankIndex) const;

    // Hardware Korg Pa700 / Pa4X catalog support (JSON, CSV, Cakewalk .ins)
    bool loadHardwareCatalogJson(const std::string& jsonPath);
    std::size_t importHardwareCatalogCsv(const std::string& csvPath);
    std::size_t importHardwareCatalogIns(const std::string& insPath);
    std::size_t generateKorgUserDefaultSlots(int slotsPerBank = 16);
    void addHardwarePreset(const SoundPatchEntry& entry);
    void clearHardwarePresets() noexcept { hardwarePresets_.clear(); }
    const std::vector<SoundPatchEntry>& hardwarePresets() const noexcept { return hardwarePresets_; }
    std::vector<std::string> hardwareCategories() const;
    std::vector<SoundPatchEntry> hardwarePresetsByCategory(const std::string& category) const;

private:
    std::array<BankMapping, kNumBanks> banks_{};
    std::vector<std::array<BankMapping, kNumBanks>> categories_;
    std::array<std::array<std::vector<SoundPatchEntry>, 16>, 10> userFamilies_{};
    std::vector<LibraryInfo> libraries_;
    std::vector<SoundPatchEntry> hardwarePresets_;
};

} // namespace prosound::core
