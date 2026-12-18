#include "core/StyleBrowserController.hpp"

#include "core/KorgMidiStylePlayer.hpp"
#include "midi/MidiSecurityTypes.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

namespace prosound::core {

QString StyleBrowserController::slotDirectory(const QString& rootDir, int userIdx, int slotIdx) {
    return QStringLiteral("%1/user_%2/slot_%3")
        .arg(rootDir)
        .arg(userIdx + 1)
        .arg(slotIdx + 1);
}

QString StyleBrowserController::slotStylePath(const QString& rootDir, int userIdx, int slotIdx, int absSlot) {
    if (absSlot < 0) {
        return QString();
    }
    const QDir dir(slotDirectory(rootDir, userIdx, slotIdx));
    if (!dir.exists()) {
        return QString();
    }
    const QStringList files = dir.entryList(QStringList{QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                                            QDir::Files | QDir::Readable, QDir::Name);
    if (absSlot >= files.size()) {
        return QString();
    }
    return dir.filePath(files.at(absSlot));
}

QVector<StyleSlotEntry> StyleBrowserController::listSlotStyles(const QString& rootDir, int userIdx, int slotIdx) {
    QVector<StyleSlotEntry> result;
    const QDir dir(slotDirectory(rootDir, userIdx, slotIdx));
    if (!dir.exists()) {
        return result;
    }
    const QStringList files = dir.entryList(QStringList{QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                                            QDir::Files | QDir::Readable, QDir::Name);
    result.reserve(files.size());
    for (int i = 0; i < files.size(); ++i) {
        const QString fp = dir.filePath(files.at(i));
        StyleSlotEntry entry;
        entry.displayName = QFileInfo(files.at(i)).completeBaseName();
        entry.filePath = fp;
        entry.absSlot = i;
        result.append(entry);
    }
    return result;
}

bool StyleBrowserController::hasStylesInSlot(const QString& rootDir, int userIdx, int slotIdx) {
    const QDir dir(slotDirectory(rootDir, userIdx, slotIdx));
    if (!dir.exists()) {
        return false;
    }
    return !dir.entryList(QStringList{QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                          QDir::Files | QDir::Readable, QDir::Name)
                .isEmpty();
}

bool StyleBrowserController::hasStylesInUser(const QString& rootDir, int userIdx) {
    for (int s = 0; s < 16; ++s) {
        if (hasStylesInSlot(rootDir, userIdx, s)) {
            return true;
        }
    }
    return false;
}

bool StyleBrowserController::deleteSlotStyle(const QString& rootDir, int userIdx, int slotIdx, int absSlot) {
    const QString path = slotStylePath(rootDir, userIdx, slotIdx, absSlot);
    if (path.isEmpty()) {
        return false;
    }
    const bool removed = QFile::remove(path);
    QFile::remove(path + QStringLiteral(".meta.json"));
    return removed;
}

StyleMetaInfo StyleBrowserController::readStyleMeta(const QString& styFilePath, int defaultInternalIndex) {
    StyleMetaInfo info;
    info.internalIndex = defaultInternalIndex;
    if (styFilePath.isEmpty()) {
        return info;
    }
    QFile mf(styFilePath + QStringLiteral(".meta.json"));
    if (mf.open(QIODevice::ReadOnly)) {
        const QJsonObject mo = QJsonDocument::fromJson(mf.readAll()).object();
        info.bankName = mo.value(QStringLiteral("bankName")).toString();
        info.styleName = mo.value(QStringLiteral("styleName")).toString();
        info.internalIndex = mo.value(QStringLiteral("internalIndex")).toInt(defaultInternalIndex);
    }
    return info;
}

bool StyleBrowserController::loadStyleDocument(const QString& styFilePath,
                                               int internalIndex,
                                               KorgMidiStylePlayer* player,
                                               KorgStyleDocument& outDoc) {
    KorgStyleBank bank;
    if (!bank.loadFromFile(styFilePath)) {
        return false;
    }
    outDoc = bank.parseStyleByIndex(internalIndex);
    if (player) {
        player->setDocument(outDoc, midi::MappingTrustStatus::Verified);
    }
    return true;
}

} // namespace prosound::core
