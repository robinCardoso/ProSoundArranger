#include "core/RegistrationMemoryController.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace prosound::core {

namespace {
const KorgMemorySnapshot kEmptySnapshot{};
}

void RegistrationMemoryController::setCurrentBank(int bank) noexcept {
    if (bank >= 0 && bank < 10) {
        currentBank_ = bank;
    }
}

const KorgMemorySnapshot& RegistrationMemoryController::slot(int bank, int slotIdx) const {
    if (bank < 0 || bank >= 10 || slotIdx < 0 || slotIdx >= 10) {
        return kEmptySnapshot;
    }
    return banks_[static_cast<std::size_t>(bank)][static_cast<std::size_t>(slotIdx)];
}

void RegistrationMemoryController::setSlot(int bank, int slotIdx, const KorgMemorySnapshot& snapshot) {
    if (bank < 0 || bank >= 10 || slotIdx < 0 || slotIdx >= 10) {
        return;
    }
    banks_[static_cast<std::size_t>(bank)][static_cast<std::size_t>(slotIdx)] = snapshot;
}

bool RegistrationMemoryController::isSlotOccupied(int bank, int slotIdx) const noexcept {
    if (bank < 0 || bank >= 10 || slotIdx < 0 || slotIdx >= 10) {
        return false;
    }
    return banks_[static_cast<std::size_t>(bank)][static_cast<std::size_t>(slotIdx)].valid;
}

bool RegistrationMemoryController::loadFromFile(const QString& filePath) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        return false;
    }
    const QJsonObject root = doc.object();
    setCurrentBank(root.value("currentBank").toInt(0));

    const QJsonArray banks = root.value("banks").toArray();
    for (int b = 0; b < 10 && b < banks.size(); ++b) {
        if (!banks.at(b).isObject()) continue;
        const QJsonArray slotArr = banks.at(b).toObject().value("slots").toArray();
        for (int sl = 0; sl < 10 && sl < slotArr.size(); ++sl) {
            if (!slotArr.at(sl).isObject()) continue;
            const QJsonObject so = slotArr.at(sl).toObject();
            KorgMemorySnapshot sn;
            sn.valid = true;
            sn.bpm = so.value("bpm").toInt(120);
            sn.variation = so.value("variation").toInt(0);
            const QJsonArray vol = so.value("volumes").toArray();
            const QJsonArray mute = so.value("mute").toArray();
            const QJsonArray solo = so.value("solo").toArray();
            for (int ch = 0; ch < 16; ++ch) {
                sn.volumes[static_cast<std::size_t>(ch)] = vol.at(ch).toInt(100);
                sn.mute[static_cast<std::size_t>(ch)] = mute.at(ch).toBool(false);
                sn.solo[static_cast<std::size_t>(ch)] = solo.at(ch).toBool(false);
            }
            sn.bassInv = so.value("bassInv").toBool(false);
            sn.manualBass = so.value("manualBass").toBool(false);
            sn.syncStop = so.value("syncStop").toBool(false);
            sn.tempoLock = so.value("tempoLock").toBool(false);
            sn.autoFill = so.value("autoFill").toBool(false);
            sn.stylePath = so.value("stylePath").toString();
            sn.styleIndex = so.value("styleIndex").toInt(0);
            const QJsonArray voicesArr = so.value("voices").toArray();
            for (int v = 0; v < 4 && v < voicesArr.size(); ++v) {
                if (!voicesArr.at(v).isObject()) continue;
                const QJsonObject vo = voicesArr.at(v).toObject();
                auto& dst = sn.voices[static_cast<std::size_t>(v)];
                dst.valid = vo.value("valid").toBool(true);
                dst.kind = vo.value("kind").toInt(0);
                dst.msb = vo.value("msb").toInt(0);
                dst.lsb = vo.value("lsb").toInt(0);
                dst.program = vo.value("program").toInt(0);
                dst.name = vo.value("name").toString();
                dst.volume = vo.value("volume").toInt(100);
                dst.mute = vo.value("mute").toBool(false);
                dst.solo = vo.value("solo").toBool(false);
                dst.octave = vo.value("octave").toInt(0);
            }
            banks_[static_cast<std::size_t>(b)][static_cast<std::size_t>(sl)] = sn;
        }
    }
    return true;
}

bool RegistrationMemoryController::saveToFile(const QString& filePath) const {
    const QFileInfo fi(filePath);
    QDir().mkpath(fi.absolutePath());

    QJsonObject root;
    root["currentBank"] = currentBank_;
    QJsonArray banks;
    for (int b = 0; b < 10; ++b) {
        QJsonObject bo;
        QJsonArray slotArr;
        for (int sl = 0; sl < 10; ++sl) {
            const KorgMemorySnapshot& sn =
                banks_[static_cast<std::size_t>(b)][static_cast<std::size_t>(sl)];
            if (!sn.valid) {
                slotArr.append(QJsonValue::Null);
                continue;
            }
            QJsonObject so;
            so["bpm"] = sn.bpm;
            so["variation"] = sn.variation;
            QJsonArray vol, mute, solo;
            for (int ch = 0; ch < 16; ++ch) {
                vol.append(sn.volumes[static_cast<std::size_t>(ch)]);
                mute.append(sn.mute[static_cast<std::size_t>(ch)]);
                solo.append(sn.solo[static_cast<std::size_t>(ch)]);
            }
            so["volumes"] = vol;
            so["mute"] = mute;
            so["solo"] = solo;
            so["bassInv"] = sn.bassInv;
            so["manualBass"] = sn.manualBass;
            so["syncStop"] = sn.syncStop;
            so["tempoLock"] = sn.tempoLock;
            so["autoFill"] = sn.autoFill;
            so["stylePath"] = sn.stylePath;
            so["styleIndex"] = sn.styleIndex;
            QJsonArray voicesArr;
            for (int v = 0; v < 4; ++v) {
                const KorgMemorySnapshot::VoiceSlot& vs = sn.voices[static_cast<std::size_t>(v)];
                QJsonObject vo;
                vo["valid"] = vs.valid;
                vo["kind"] = vs.kind;
                vo["msb"] = vs.msb;
                vo["lsb"] = vs.lsb;
                vo["program"] = vs.program;
                vo["name"] = vs.name;
                vo["volume"] = vs.volume;
                vo["mute"] = vs.mute;
                vo["solo"] = vs.solo;
                vo["octave"] = vs.octave;
                voicesArr.append(vo);
            }
            so["voices"] = voicesArr;
            slotArr.append(so);
        }
        bo["slots"] = slotArr;
        banks.append(bo);
    }
    root["banks"] = banks;

    QFile f(filePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return true;
}

} // namespace prosound::core
