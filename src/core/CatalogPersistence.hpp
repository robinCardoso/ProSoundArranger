#pragma once

#include "core/SoundCatalog.hpp"

#include <QString>
#include <vector>

namespace prosound::core {

struct PersistedPackMeta {
    std::string libraryId;
    std::string displayName;
    int targetUserIndex{0};
    int presetCount{0};
    int priority{10};
    bool isHardwareKorg{false};
};

/// Saves and loads SoundCatalog (libraries, priorities, banks, slots, userPacks, userFamilies) in JSON.
/// Validates library paths on load without discarding missing-library entries.
class CatalogPersistence {
public:
    static bool saveToFile(const SoundCatalog& catalog, const QString& filePath);
    static bool loadFromFile(SoundCatalog& catalog, const QString& filePath);

    static bool saveControllerState(const SoundCatalog& catalog,
                                    const std::vector<PersistedPackMeta>& packs,
                                    const QString& filePath);
    static bool loadControllerState(SoundCatalog& catalog,
                                    std::vector<PersistedPackMeta>& packs,
                                    const QString& filePath);
};

} // namespace prosound::core
