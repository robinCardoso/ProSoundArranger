#include "core/CatalogPersistence.hpp"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace prosound::core {

bool CatalogPersistence::saveToFile(const SoundCatalog& catalog, const QString& filePath) {
    QJsonObject root;

    QJsonArray libsArr;
    for (const auto& lib : catalog.libraries()) {
        QJsonObject libObj;
        libObj["id"] = QString::fromStdString(lib.id);
        libObj["path"] = QString::fromStdString(lib.path);
        libObj["priority"] = lib.priority;
        libsArr.append(libObj);
    }
    root["libraries"] = libsArr;

    QJsonArray banksArr;
    for (std::size_t b = 0; b < SoundCatalog::kNumBanks; ++b) {
        const auto& bank = catalog.bank(b);
        QJsonObject bankObj;
        bankObj["index"] = static_cast<int>(b);
        bankObj["name"] = QString::fromStdString(bank.bankName);
        bankObj["msb"] = bank.msb;
        bankObj["lsb"] = bank.lsb;

        QJsonArray entriesArr;
        for (std::size_t s = 0; s < SoundCatalog::kSlotsPerBank; ++s) {
            if (!bank.entries[s].has_value()) continue;
            const auto& e = *bank.entries[s];
            QJsonObject entryObj;
            entryObj["slot"] = static_cast<int>(s);
            entryObj["msb"] = e.address.msb;
            entryObj["lsb"] = e.address.lsb;
            entryObj["program"] = e.address.program;
            entryObj["name"] = QString::fromStdString(e.name);
            entryObj["engineId"] = QString::fromStdString(e.engineId);
            entryObj["libraryPath"] = QString::fromStdString(e.libraryPath);
            entryObj["internalPresetIndex"] = e.internalPresetIndex;
            entryObj["priority"] = e.priority;
            entriesArr.append(entryObj);
        }
        bankObj["entries"] = entriesArr;
        banksArr.append(bankObj);
    }
    root["banks"] = banksArr;

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return file.commit();
}

bool CatalogPersistence::loadFromFile(SoundCatalog& catalog, const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        return false;
    }
    const QJsonObject root = doc.object();

    SoundCatalog loaded;
    const QJsonArray libsArr = root["libraries"].toArray();
    for (const auto& val : libsArr) {
        const QJsonObject obj = val.toObject();
        LibraryInfo info;
        info.id = obj["id"].toString().toStdString();
        info.path = obj["path"].toString().toStdString();
        info.priority = obj["priority"].toInt(0);
        info.available = QFileInfo::exists(obj["path"].toString());
        loaded.registerLibrary(info);
    }

    const QJsonArray banksArr = root["banks"].toArray();
    for (const auto& bVal : banksArr) {
        const QJsonObject bankObj = bVal.toObject();
        const int bIdx = bankObj["index"].toInt(-1);
        if (bIdx < 0 || bIdx >= static_cast<int>(SoundCatalog::kNumBanks)) continue;

        loaded.setBankAddress(
            static_cast<std::size_t>(bIdx),
            static_cast<std::uint8_t>(bankObj["msb"].toInt(0)),
            static_cast<std::uint8_t>(bankObj["lsb"].toInt(0)),
            bankObj["name"].toString().toStdString());

        const QJsonArray entriesArr = bankObj["entries"].toArray();
        for (const auto& eVal : entriesArr) {
            const QJsonObject eObj = eVal.toObject();
            const int sIdx = eObj["slot"].toInt(-1);
            if (sIdx < 0 || sIdx >= static_cast<int>(SoundCatalog::kSlotsPerBank)) continue;

            SoundPatchEntry entry;
            entry.address.msb = static_cast<std::uint8_t>(eObj["msb"].toInt(0));
            entry.address.lsb = static_cast<std::uint8_t>(eObj["lsb"].toInt(0));
            entry.address.program = static_cast<std::uint8_t>(eObj["program"].toInt(0));
            entry.name = eObj["name"].toString().toStdString();
            entry.engineId = eObj["engineId"].toString().toStdString();
            entry.libraryPath = eObj["libraryPath"].toString().toStdString();
            entry.internalPresetIndex = eObj["internalPresetIndex"].toInt(-1);
            entry.priority = eObj["priority"].toInt(0);
            loaded.assignPatch(static_cast<std::size_t>(bIdx), static_cast<std::size_t>(sIdx), entry);
        }
    }

    catalog = std::move(loaded);
    return true;
}

bool CatalogPersistence::saveControllerState(const SoundCatalog& catalog,
                                             const std::vector<PersistedPackMeta>& packs,
                                             const QString& filePath) {
    QJsonObject root;

    QJsonArray packsArr;
    for (const auto& p : packs) {
        QJsonObject obj;
        obj["libraryId"] = QString::fromStdString(p.libraryId);
        obj["displayName"] = QString::fromStdString(p.displayName);
        obj["targetUserIndex"] = p.targetUserIndex;
        obj["presetCount"] = p.presetCount;
        obj["priority"] = p.priority;
        obj["isHardwareKorg"] = p.isHardwareKorg;
        packsArr.append(obj);
    }
    root["userPacks"] = packsArr;

    QJsonArray hwArr;
    for (const auto& hp : catalog.hardwarePresets()) {
        if (!hp.isHardwareKorg) continue;
        if (hp.libraryPath.find("korg_pa_factory.json") != std::string::npos) continue;
        QJsonObject obj;
        obj["category"] = QString::fromStdString(hp.category);
        obj["name"] = QString::fromStdString(hp.name);
        obj["msb"] = hp.address.msb;
        obj["lsb"] = hp.address.lsb;
        obj["program"] = hp.address.program;
        obj["isDrumKit"] = hp.isDrumKit;
        obj["libraryPath"] = QString::fromStdString(hp.libraryPath);
        hwArr.append(obj);
    }
    root["hardwarePresets"] = hwArr;

    QJsonArray familiesArr;
    for (std::size_t u = 0; u < 10; ++u) {
        for (std::size_t f = 0; f < 16; ++f) {
            const auto& patches = catalog.getUserFamilyPatches(u, f);
            if (patches.empty()) continue;
            QJsonObject famObj;
            famObj["userIdx"] = static_cast<int>(u);
            famObj["familyIdx"] = static_cast<int>(f);
            QJsonArray entriesArr;
            for (const auto& e : patches) {
                QJsonObject eObj;
                eObj["name"] = QString::fromStdString(e.name);
                eObj["msb"] = e.address.msb;
                eObj["lsb"] = e.address.lsb;
                eObj["program"] = e.address.program;
                eObj["libraryPath"] = QString::fromStdString(e.libraryPath);
                entriesArr.append(eObj);
            }
            famObj["entries"] = entriesArr;
            familiesArr.append(famObj);
        }
    }
    root["userFamilies"] = familiesArr;

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return file.commit();
}

bool CatalogPersistence::loadControllerState(SoundCatalog& catalog,
                                             std::vector<PersistedPackMeta>& packs,
                                             const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }

    const QJsonObject root = doc.object();
    std::vector<PersistedPackMeta> loadedPacks;
    const QJsonArray packsArr = root["userPacks"].toArray();
    for (const auto& v : packsArr) {
        if (!v.isObject()) continue;
        const QJsonObject obj = v.toObject();
        PersistedPackMeta meta;
        meta.libraryId = obj["libraryId"].toString().toStdString();
        meta.displayName = obj["displayName"].toString().toStdString();
        meta.targetUserIndex = obj["targetUserIndex"].toInt(0);
        meta.presetCount = obj["presetCount"].toInt(0);
        meta.priority = obj["priority"].toInt(10);
        meta.isHardwareKorg = obj["isHardwareKorg"].toBool(false);
        if (meta.libraryId.empty() || meta.targetUserIndex < 0 || meta.targetUserIndex >= 10) {
            continue;
        }
        loadedPacks.push_back(std::move(meta));
    }

    SoundCatalog loadedCatalog;
    const QJsonArray familiesArr = root["userFamilies"].toArray();
    for (const auto& v : familiesArr) {
        if (!v.isObject()) continue;
        const QJsonObject famObj = v.toObject();
        const int u = famObj["userIdx"].toInt(-1);
        const int f = famObj["familyIdx"].toInt(-1);
        if (u < 0 || u >= 10 || f < 0 || f >= 16) continue;

        const QJsonArray entriesArr = famObj["entries"].toArray();
        for (const auto& ev : entriesArr) {
            if (!ev.isObject()) continue;
            const QJsonObject eObj = ev.toObject();
            const int msb = eObj["msb"].toInt(-1);
            const int lsb = eObj["lsb"].toInt(-1);
            const int prog = eObj["program"].toInt(-1);
            if (msb < 0 || msb > 127 || lsb < 0 || lsb > 127 || prog < 0 || prog > 127) continue;

            SoundPatchEntry entry;
            entry.name = eObj["name"].toString().toStdString();
            entry.address = MidiAddress{
                static_cast<std::uint8_t>(msb),
                static_cast<std::uint8_t>(lsb),
                static_cast<std::uint8_t>(prog)
            };
            entry.libraryPath = eObj["libraryPath"].toString().toStdString();
            loadedCatalog.addPatchToUserFamily(static_cast<std::size_t>(u), static_cast<std::size_t>(f), entry);
        }
    }

    const QJsonArray hwArr = root["hardwarePresets"].toArray();
    for (const auto& hv : hwArr) {
        if (!hv.isObject()) continue;
        const QJsonObject hObj = hv.toObject();
        const int msb = hObj["msb"].toInt(-1);
        const int lsb = hObj["lsb"].toInt(-1);
        const int prog = hObj["program"].toInt(-1);
        if (msb < 0 || msb > 127 || lsb < 0 || lsb > 127 || prog < 0 || prog > 127) continue;

        SoundPatchEntry entry;
        entry.category = hObj["category"].toString("USER").toStdString();
        entry.name = hObj["name"].toString().toStdString();
        if (entry.name.empty()) continue;
        entry.engineId = "korg_pa";
        entry.isHardwareKorg = true;
        entry.isDrumKit = hObj["isDrumKit"].toBool(msb == 120);
        entry.libraryPath = hObj["libraryPath"].toString().toStdString();
        entry.address = MidiAddress{
            static_cast<std::uint8_t>(msb),
            static_cast<std::uint8_t>(lsb),
            static_cast<std::uint8_t>(prog)
        };
        loadedCatalog.addHardwarePreset(entry);
    }

    packs = std::move(loadedPacks);
    catalog = std::move(loadedCatalog);
    return true;
}

} // namespace prosound::core
