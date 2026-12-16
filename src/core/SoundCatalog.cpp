#include "core/SoundCatalog.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <sstream>

namespace prosound::core {

SoundCatalog::SoundCatalog() : categories_(kNumCategories) {
    for (std::size_t i = 0; i < kNumBanks; ++i) {
        banks_[i].bankName = "Bank " + std::to_string(i + 1);
        banks_[i].msb = 0;
        banks_[i].lsb = static_cast<std::uint8_t>(i);
    }
}

void SoundCatalog::registerLibrary(const LibraryInfo& info) {
    for (auto& lib : libraries_) {
        if (lib.id == info.id) {
            lib = info;
            return;
        }
    }
    libraries_.push_back(info);
}

void SoundCatalog::removeLibrary(const std::string& libraryId) {
    std::string removedPath;
    for (const auto& lib : libraries_) {
        if (lib.id == libraryId) {
            removedPath = lib.path;
            break;
        }
    }
    libraries_.erase(
        std::remove_if(libraries_.begin(), libraries_.end(),
                       [&libraryId](const LibraryInfo& l) { return l.id == libraryId; }),
        libraries_.end());

    if (!removedPath.empty()) {
        for (auto& b : banks_) {
            for (auto& slot : b.entries) {
                if (slot.has_value() && slot->libraryPath == removedPath) {
                    slot.reset();
                }
            }
        }
        for (auto& cat : categories_) {
            for (auto& b : cat) {
                for (auto& slot : b.entries) {
                    if (slot.has_value() && slot->libraryPath == removedPath) {
                        slot.reset();
                    }
                }
            }
        }
    }
}

void SoundCatalog::setLibraryPriority(const std::string& libraryId, int priority) {
    std::string targetPath;
    for (auto& lib : libraries_) {
        if (lib.id == libraryId) {
            lib.priority = priority;
            targetPath = lib.path;
            break;
        }
    }
    if (!targetPath.empty()) {
        for (auto& b : banks_) {
            for (auto& slot : b.entries) {
                if (slot.has_value() && slot->libraryPath == targetPath) {
                    slot->priority = priority;
                }
            }
        }
        for (auto& cat : categories_) {
            for (auto& b : cat) {
                for (auto& slot : b.entries) {
                    if (slot.has_value() && slot->libraryPath == targetPath) {
                        slot->priority = priority;
                    }
                }
            }
        }
    }
}

void SoundCatalog::setBankAddress(std::size_t bankIndex, std::uint8_t msb, std::uint8_t lsb, const std::string& name) {
    if (bankIndex >= kNumBanks) return;
    banks_[bankIndex].msb = msb;
    banks_[bankIndex].lsb = lsb;
    if (!name.empty()) {
        banks_[bankIndex].bankName = name;
    }
}

bool SoundCatalog::assignPatch(std::size_t bankIndex, std::size_t slotIndex, const SoundPatchEntry& entry) {
    return assignVisualPatch(0, bankIndex, slotIndex, entry);
}

bool SoundCatalog::assignVisualPatch(std::size_t categoryIndex, std::size_t bankIndex, std::size_t slotIndex, const SoundPatchEntry& entry) {
    if (categoryIndex >= kNumCategories || bankIndex >= kNumBanks || slotIndex >= kSlotsPerBank) return false;
    categories_[categoryIndex][bankIndex].entries[slotIndex] = entry;
    if (categoryIndex == 0) {
        banks_[bankIndex].entries[slotIndex] = entry;
    }
    return true;
}

std::size_t SoundCatalog::classifyGmFamily(const SoundPatchEntry& entry, bool isGmLibrary) noexcept {
    if (entry.address.msb >= 120 || (entry.address.msb == 1 && entry.address.lsb == 0)) return 14; // Drums
    if (!isGmLibrary || entry.address.msb != 0 || entry.address.lsb != 0) return 15; // User
    const std::uint8_t p = entry.address.program;
    if (p <= 3 || p == 6 || p == 7) return 0;   // Piano
    if (p == 4 || p == 5) return 1;              // E.Piano
    if (p >= 16 && p <= 20) return 2;            // Organ
    if (p >= 21 && p <= 23) return 9;            // Accordion
    if (p >= 24 && p <= 31) return 3;            // Guitar
    if (p >= 32 && p <= 39) return 4;            // Bass
    if (p >= 40 && p <= 51) return 5;            // Strings
    if (p >= 52 && p <= 55) return 11;           // Choir
    if (p >= 56 && p <= 63) return 6;            // Brass
    if (p >= 64 && p <= 79) return 8;            // Woodwind
    if (p >= 80 && p <= 87) return 7;            // Synth
    if (p >= 88 && p <= 95) return 10;           // Pads
    if (p >= 104 && p <= 111) return 12;         // Ethnic
    return 13;                                   // SFX / Percussive
}

bool SoundCatalog::addPatchToUserFamily(std::size_t userIdx, std::size_t familyIdx, const SoundPatchEntry& entry) {
    if (userIdx >= 10 || familyIdx >= 16) return false;
    userFamilies_[userIdx][familyIdx].push_back(entry);
    return true;
}

bool SoundCatalog::setUserFamilyPatch(std::size_t userIdx, std::size_t familyIdx, std::size_t slotIdx, const SoundPatchEntry& entry) {
    if (userIdx >= 10 || familyIdx >= 16) return false;
    auto& vec = userFamilies_[userIdx][familyIdx];
    if (slotIdx < vec.size()) {
        vec[slotIdx] = entry;
    } else {
        vec.push_back(entry);
    }
    return true;
}

const std::vector<SoundPatchEntry>& SoundCatalog::getUserFamilyPatches(std::size_t userIdx, std::size_t familyIdx) const {
    static const std::vector<SoundPatchEntry> kEmpty;
    if (userIdx >= 10 || familyIdx >= 16) return kEmpty;
    return userFamilies_[userIdx][familyIdx];
}

bool SoundCatalog::movePatch(std::size_t fromBank, std::size_t fromSlot, std::size_t toBank, std::size_t toSlot) {
    if (fromBank >= kNumBanks || fromSlot >= kSlotsPerBank ||
        toBank >= kNumBanks || toSlot >= kSlotsPerBank) {
        return false;
    }
    if (!categories_[0][fromBank].entries[fromSlot].has_value()) {
        return false;
    }
    categories_[0][toBank].entries[toSlot] = categories_[0][fromBank].entries[fromSlot];
    banks_[toBank].entries[toSlot] = categories_[0][fromBank].entries[fromSlot];
    if (fromBank != toBank || fromSlot != toSlot) {
        categories_[0][fromBank].entries[fromSlot].reset();
        banks_[fromBank].entries[fromSlot].reset();
    }
    return true;
}

void SoundCatalog::clearSlot(std::size_t bankIndex, std::size_t slotIndex) {
    if (bankIndex >= kNumBanks || slotIndex >= kSlotsPerBank) return;
    categories_[0][bankIndex].entries[slotIndex].reset();
    banks_[bankIndex].entries[slotIndex].reset();
}

std::optional<SoundPatchEntry> SoundCatalog::getSlot(std::size_t bankIndex, std::size_t slotIndex) const {
    return getVisualSlot(0, bankIndex, slotIndex);
}

std::optional<SoundPatchEntry> SoundCatalog::getVisualSlot(std::size_t categoryIndex, std::size_t bankIndex, std::size_t slotIndex) const {
    if (categoryIndex >= kNumCategories || bankIndex >= kNumBanks || slotIndex >= kSlotsPerBank) return std::nullopt;
    return categories_[categoryIndex][bankIndex].entries[slotIndex];
}

std::optional<SoundPatchEntry> SoundCatalog::findByMidiAddress(const MidiAddress& addr) const {
    return resolveByMidiAddress(addr, false);
}

std::optional<SoundPatchEntry> SoundCatalog::resolveByMidiAddress(const MidiAddress& addr, bool isDrumChannel) const {
    auto findBest = [this](const MidiAddress& target) -> std::optional<SoundPatchEntry> {
        std::optional<SoundPatchEntry> best;
        for (const auto& b : banks_) {
            for (const auto& s : b.entries) {
                if (s.has_value() && s->address == target) {
                    if (!best.has_value() || s->priority > best->priority ||
                        (s->priority == best->priority && s->libraryPath < best->libraryPath)) {
                        best = s;
                    }
                }
            }
        }
        return best;
    };

    if (isDrumChannel) {
        if (auto drum128 = findBest(MidiAddress{128, addr.lsb, addr.program})) {
            return drum128;
        }
        if (auto drum120 = findBest(MidiAddress{120, addr.lsb, addr.program})) {
            return drum120;
        }
    }
    return findBest(addr);
}

const BankMapping& SoundCatalog::bank(std::size_t bankIndex) const {
    return banks_.at(bankIndex);
}

namespace {

std::string trimCopy(const std::string& s) {
    std::size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    std::size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

bool extractJsonStringField(const std::string& obj, const std::string& key, std::string& out) {
    const std::string pat = "\"" + key + "\"";
    const auto kpos = obj.find(pat);
    if (kpos == std::string::npos) return false;
    const auto colon = obj.find(':', kpos + pat.size());
    if (colon == std::string::npos) return false;
    auto q1 = obj.find('"', colon + 1);
    if (q1 == std::string::npos) return false;
    ++q1;
    std::string val;
    while (q1 < obj.size()) {
        if (obj[q1] == '\\' && q1 + 1 < obj.size()) {
            val.push_back(obj[q1 + 1]);
            q1 += 2;
            continue;
        }
        if (obj[q1] == '"') {
            out = val;
            return true;
        }
        val.push_back(obj[q1++]);
    }
    return false;
}

bool extractJsonIntField(const std::string& obj, const std::string& key, int& out) {
    const std::string pat = "\"" + key + "\"";
    const auto kpos = obj.find(pat);
    if (kpos == std::string::npos) return false;
    const auto colon = obj.find(':', kpos + pat.size());
    if (colon == std::string::npos) return false;
    std::size_t pos = colon + 1;
    while (pos < obj.size() && std::isspace(static_cast<unsigned char>(obj[pos]))) ++pos;
    if (pos >= obj.size()) return false;
    try {
        out = std::stoi(obj.substr(pos));
        return true;
    } catch (...) {
        return false;
    }
}

bool extractJsonBoolField(const std::string& obj, const std::string& key, bool& out) {
    const std::string pat = "\"" + key + "\"";
    const auto kpos = obj.find(pat);
    if (kpos == std::string::npos) return false;
    const auto colon = obj.find(':', kpos + pat.size());
    if (colon == std::string::npos) return false;
    std::size_t pos = colon + 1;
    while (pos < obj.size() && std::isspace(static_cast<unsigned char>(obj[pos]))) ++pos;
    if (obj.compare(pos, 4, "true") == 0) {
        out = true;
        return true;
    }
    if (obj.compare(pos, 5, "false") == 0) {
        out = false;
        return true;
    }
    return false;
}

} // namespace

bool SoundCatalog::loadHardwareCatalogJson(const std::string& jsonPath) {
    std::ifstream in(jsonPath);
    if (!in.is_open()) {
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string text = ss.str();

    const auto presetsPos = text.find("\"presets\"");
    if (presetsPos == std::string::npos) {
        return false;
    }
    const auto arrStart = text.find('[', presetsPos);
    if (arrStart == std::string::npos) {
        return false;
    }

    std::size_t loadedCount = 0;
    std::size_t pos = arrStart + 1;
    while (pos < text.size()) {
        const auto objStart = text.find('{', pos);
        const auto arrEnd = text.find(']', pos);
        if (objStart == std::string::npos || (arrEnd != std::string::npos && arrEnd < objStart)) {
            break;
        }
        const auto objEnd = text.find('}', objStart);
        if (objEnd == std::string::npos) {
            break;
        }
        const std::string obj = text.substr(objStart, objEnd - objStart + 1);
        pos = objEnd + 1;

        std::string name;
        if (!extractJsonStringField(obj, "name", name) || name.empty()) {
            continue;
        }
        std::string category = "User";
        extractJsonStringField(obj, "category", category);

        int msb = 121;
        int lsb = 0;
        int pc = 0;
        bool isDrum = false;
        extractJsonIntField(obj, "msb", msb);
        extractJsonIntField(obj, "lsb", lsb);
        extractJsonIntField(obj, "program", pc);
        extractJsonBoolField(obj, "isDrumKit", isDrum);

        SoundPatchEntry entry;
        entry.name = name;
        entry.category = category;
        entry.engineId = "korg_pa";
        entry.libraryPath = jsonPath;
        entry.isHardwareKorg = true;
        entry.isDrumKit = isDrum || (msb == 120);
        entry.address.msb = static_cast<std::uint8_t>(std::clamp(msb, 0, 127));
        entry.address.lsb = static_cast<std::uint8_t>(std::clamp(lsb, 0, 127));
        entry.address.program = static_cast<std::uint8_t>(std::clamp(pc, 0, 127));
        hardwarePresets_.push_back(std::move(entry));
        ++loadedCount;
    }
    return loadedCount > 0;
}

std::size_t SoundCatalog::importHardwareCatalogCsv(const std::string& csvPath) {
    std::ifstream in(csvPath);
    if (!in.is_open()) {
        return 0;
    }
    std::size_t imported = 0;
    std::string line;
    while (std::getline(in, line)) {
        const std::string trimmed = trimCopy(line);
        if (trimmed.empty() || trimmed[0] == '#') {
            continue;
        }
        std::vector<std::string> cols;
        std::stringstream ls(trimmed);
        std::string cell;
        while (std::getline(ls, cell, ';')) {
            cols.push_back(trimCopy(cell));
        }
        if (cols.size() < 5) {
            continue;
        }
        // Skip header row (Categoria;Nome;MSB;LSB;PC;IsDrum)
        if (cols[2] == "MSB" || cols[2] == "msb") {
            continue;
        }
        try {
            const int msb = std::stoi(cols[2]);
            const int lsb = std::stoi(cols[3]);
            const int pc = std::stoi(cols[4]);
            bool isDrum = (msb == 120);
            if (cols.size() >= 6) {
                const std::string& d = cols[5];
                isDrum = (d == "1" || d == "true" || d == "TRUE" || d == "sim" || d == "SIM");
            }
            SoundPatchEntry entry;
            entry.category = cols[0].empty() ? "User" : cols[0];
            entry.name = cols[1];
            if (entry.name.empty()) continue;
            entry.engineId = "korg_pa";
            entry.libraryPath = csvPath;
            entry.isHardwareKorg = true;
            entry.isDrumKit = isDrum;
            entry.address.msb = static_cast<std::uint8_t>(std::clamp(msb, 0, 127));
            entry.address.lsb = static_cast<std::uint8_t>(std::clamp(lsb, 0, 127));
            entry.address.program = static_cast<std::uint8_t>(std::clamp(pc, 0, 127));
            hardwarePresets_.push_back(std::move(entry));
            ++imported;
        } catch (...) {
            continue;
        }
    }
    return imported;
}

void SoundCatalog::addHardwarePreset(const SoundPatchEntry& entry) {
    hardwarePresets_.push_back(entry);
}

std::size_t SoundCatalog::importHardwareCatalogIns(const std::string& insPath) {
    std::ifstream in(insPath);
    if (!in.is_open()) {
        return 0;
    }

    // Parse Cakewalk .ins:
    // - Patch group sections: [GroupName] (or .Patch Names -> [GroupName]) with `pc=PresetName`
    // - Bank mapping: `Patch[bank]=GroupName` or under `[BankSelect]` `bank=GroupName` where bank = msb * 128 + lsb
    std::map<std::string, std::vector<std::pair<int, std::string>>> patchGroups;
    std::vector<std::pair<int, std::string>> bankToGroup;

    std::string currentSection;
    std::string line;
    while (std::getline(in, line)) {
        // Strip inline comments starting with ';'
        const auto semi = line.find(';');
        if (semi != std::string::npos) {
            line = line.substr(0, semi);
        }
        const std::string trimmed = trimCopy(line);
        if (trimmed.empty()) continue;

        if (trimmed.front() == '[' && trimmed.back() == ']') {
            currentSection = trimCopy(trimmed.substr(1, trimmed.size() - 2));
            continue;
        }
        if (trimmed.front() == '.') {
            // e.g. ".Patch Names" or ".Instrument Definitions"
            continue;
        }

        const auto eq = trimmed.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trimCopy(trimmed.substr(0, eq));
        const std::string val = trimCopy(trimmed.substr(eq + 1));
        if (key.empty() || val.empty()) continue;

        // Check `Patch[15488]=GroupName`
        if (key.rfind("Patch[", 0) == 0 && key.back() == ']') {
            const std::string bankStr = key.substr(6, key.size() - 7);
            if (bankStr != "*") {
                try {
                    const int bank = std::stoi(bankStr);
                    bankToGroup.emplace_back(bank, val);
                } catch (...) {}
            }
            continue;
        }

        if (currentSection == "BankSelect" || currentSection == "Bank Select") {
            try {
                const int bank = std::stoi(key);
                bankToGroup.emplace_back(bank, val);
            } catch (...) {}
            continue;
        }

        if (!currentSection.empty() && currentSection != "Patch Names" &&
            currentSection != "Instrument Definitions" && currentSection != "Note Names" &&
            currentSection != "Controller Names") {
            try {
                const int pc = std::stoi(key);
                if (pc >= 0 && pc <= 127) {
                    patchGroups[currentSection].emplace_back(pc, val);
                }
            } catch (...) {}
        }
    }

    std::size_t imported = 0;
    for (const auto& [bank, groupName] : bankToGroup) {
        const auto it = patchGroups.find(groupName);
        if (it == patchGroups.end()) continue;
        const int msb = std::clamp(bank / 128, 0, 127);
        const int lsb = std::clamp(bank % 128, 0, 127);
        for (const auto& [pc, patchName] : it->second) {
            SoundPatchEntry entry;
            entry.category = groupName;
            entry.name = patchName;
            entry.engineId = "korg_pa";
            entry.libraryPath = insPath;
            entry.isHardwareKorg = true;
            entry.isDrumKit = (msb == 120);
            entry.address.msb = static_cast<std::uint8_t>(msb);
            entry.address.lsb = static_cast<std::uint8_t>(lsb);
            entry.address.program = static_cast<std::uint8_t>(pc);
            hardwarePresets_.push_back(std::move(entry));
            ++imported;
        }
    }
    return imported;
}

std::size_t SoundCatalog::generateKorgUserDefaultSlots(int slotsPerBank) {
    const int count = std::clamp(slotsPerBank, 1, 128);
    std::size_t added = 0;
    for (int u = 0; u < 4; ++u) {
        const std::string cat = "USER " + std::to_string(u + 1);
        const std::uint8_t lsb = static_cast<std::uint8_t>(64 + u);
        for (int pc = 0; pc < count; ++pc) {
            SoundPatchEntry entry;
            entry.category = cat;
            entry.name = cat + " Slot " + std::to_string(pc + 1);
            entry.engineId = "korg_pa";
            entry.isHardwareKorg = true;
            entry.isDrumKit = false;
            entry.address = MidiAddress{121, lsb, static_cast<std::uint8_t>(pc)};
            hardwarePresets_.push_back(std::move(entry));
            ++added;
        }
    }
    for (int pc = 0; pc < count; ++pc) {
        SoundPatchEntry entry;
        entry.category = "USER DK";
        entry.name = "USER DK Slot " + std::to_string(pc + 1);
        entry.engineId = "korg_pa";
        entry.isHardwareKorg = true;
        entry.isDrumKit = true;
        entry.address = MidiAddress{120, 64, static_cast<std::uint8_t>(pc)};
        hardwarePresets_.push_back(std::move(entry));
        ++added;
    }
    return added;
}

bool SoundCatalog::renameUserFamilyPatch(std::size_t userIdx, std::size_t familyIdx, std::size_t slotIdx, const std::string& newName) {
    if (userIdx >= 10 || familyIdx >= 16 || newName.empty()) return false;
    auto& vec = userFamilies_[userIdx][familyIdx];
    if (slotIdx >= vec.size()) return false;
    vec[slotIdx].name = newName;
    return true;
}

bool SoundCatalog::removeUserFamilyPatch(std::size_t userIdx, std::size_t familyIdx, std::size_t slotIdx) {
    if (userIdx >= 10 || familyIdx >= 16) return false;
    auto& vec = userFamilies_[userIdx][familyIdx];
    if (slotIdx >= vec.size()) return false;
    vec.erase(vec.begin() + static_cast<std::ptrdiff_t>(slotIdx));
    return true;
}

std::vector<std::string> SoundCatalog::hardwareCategories() const {
    std::vector<std::string> cats;
    for (const auto& p : hardwarePresets_) {
        if (std::find(cats.begin(), cats.end(), p.category) == cats.end()) {
            cats.push_back(p.category);
        }
    }
    return cats;
}

std::vector<SoundPatchEntry> SoundCatalog::hardwarePresetsByCategory(const std::string& category) const {
    std::vector<SoundPatchEntry> out;
    for (const auto& p : hardwarePresets_) {
        if (category.empty() || p.category == category) {
            out.push_back(p);
        }
    }
    return out;
}

} // namespace prosound::core
