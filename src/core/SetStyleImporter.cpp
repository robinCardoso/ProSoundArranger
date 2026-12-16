#include "SetStyleImporter.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

namespace prosound::core {

QList<SetBankInfo> SetStyleImporter::scanSetDirectory(const QString& setDirPath) {
    QList<SetBankInfo> banks;
    const QDir rootDir(setDirPath);
    if (!rootDir.exists()) {
        return banks;
    }

    QDir styleDir(rootDir.filePath(QStringLiteral("STYLE")));
    if (!styleDir.exists()) {
        styleDir = rootDir;
    }

    const QStringList styFiles = styleDir.entryList(
        {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
        QDir::Files | QDir::Readable,
        QDir::Name);

    for (const QString& fileName : styFiles) {
        const QFileInfo fi(styleDir.filePath(fileName));
        SetBankInfo bank;
        bank.bankName = fi.completeBaseName();

        QFile f(fi.absoluteFilePath());
        QByteArray data;
        if (f.open(QIODevice::ReadOnly)) {
            data = f.read(4096);
        }

        const int korfIdx = data.indexOf("KORF");
        if (korfIdx >= 0 && korfIdx + 13 + 24 <= data.size()) {
            int pos = korfIdx + 13;
            for (int i = 0; i < 64 && pos + 24 <= data.size(); ++i, pos += 24) {
                const QByteArray nameBytes = data.mid(pos, 16);
                const int nul = nameBytes.indexOf('\0');
                const QByteArray trimmed = (nul >= 0) ? nameBytes.left(nul) : nameBytes;
                const QString styleName = QString::fromLatin1(trimmed).trimmed();
                if (styleName.isEmpty()) {
                    break;
                }
                bool printable = true;
                for (QChar ch : styleName) {
                    if (ch.unicode() < 32 || ch.unicode() > 126) {
                        printable = false;
                        break;
                    }
                }
                if (!printable) {
                    break;
                }
                SetStyleEntry entry;
                entry.bankName = bank.bankName;
                entry.styleName = styleName;
                entry.sourceFilePath = fi.absoluteFilePath();
                entry.internalIndex = i;
                entry.bpm = 0; // BPM não lido no cabeçalho de diretório
                bank.styles.append(entry);
            }
        }

        if (bank.styles.isEmpty()) {
            SetStyleEntry entry;
            entry.bankName = bank.bankName;
            entry.styleName = fi.completeBaseName();
            entry.sourceFilePath = fi.absoluteFilePath();
            entry.bpm = 0;
            bank.styles.append(entry);
        }

        banks.append(bank);
    }

    return banks;
}

QList<ImportedStyleEntry> SetStyleImporter::importSelectedStyles(
    const QList<SetStyleEntry>& selected,
    int targetUserIndex,
    const QString& projectRootPath,
    int startSlot,
    const std::function<SlotConflictAction(int slotIndex, const QString& existingFile)>& onConflict) {
    QList<ImportedStyleEntry> imported;
    if (targetUserIndex < 0 || targetUserIndex >= 10 || startSlot < 0) {
        return imported;
    }

    const QString baseDir = projectRootPath.isEmpty() ? QDir::currentPath() : projectRootPath;
    const QString destDirPath = QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                                    .arg(baseDir)
                                    .arg(targetUserIndex + 1)
                                    .arg(startSlot + 1);
    QDir destDir(destDirPath);
    destDir.mkpath(QStringLiteral("."));

    for (const auto& item : selected) {
        const QFileInfo srcInfo(item.sourceFilePath);
        if (!srcInfo.exists() || !srcInfo.isFile()) {
            continue;
        }

        QString safeName = item.styleName.trimmed();
        safeName.replace(QLatin1Char('/'), QLatin1Char('_'));
        safeName.replace(QLatin1Char('\\'), QLatin1Char('_'));
        safeName.replace(QLatin1Char(':'), QLatin1Char('_'));
        if (safeName.isEmpty()) {
            safeName = srcInfo.completeBaseName();
        }
        const QString destFileName = safeName + QStringLiteral(".STY");
        const QString destPath = destDir.filePath(destFileName);

        if (QFile::exists(destPath)) {
            SlotConflictAction action = SlotConflictAction::Overwrite;
            if (onConflict) {
                action = onConflict(startSlot, destFileName);
            }
            if (action == SlotConflictAction::Cancel) {
                break;
            }
            if (action == SlotConflictAction::Skip) {
                continue;
            }
            QFile::remove(destPath);
        }

        if (QFileInfo(destPath).absoluteFilePath() != srcInfo.absoluteFilePath()) {
            if (!QFile::copy(srcInfo.absoluteFilePath(), destPath)) {
                continue;
            }
        }

        ImportedStyleEntry out;
        out.slotIndex = startSlot;
        out.internalIndex = item.internalIndex;
        out.bankName = item.bankName;
        out.styleName = item.styleName;
        out.internalFilePath = destPath;
        out.bpm = item.bpm;
        out.trustStatus = midi::MappingTrustStatus::Draft;

        QJsonObject meta;
        meta[QStringLiteral("styleName")] = item.styleName;
        meta[QStringLiteral("bankName")] = item.bankName;
        meta[QStringLiteral("internalIndex")] = item.internalIndex;
        meta[QStringLiteral("slotIndex")] = startSlot;
        QFile metaFile(destPath + QStringLiteral(".meta.json"));
        if (metaFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
            metaFile.write(QJsonDocument(meta).toJson(QJsonDocument::Compact));
        }

        imported.append(out);
    }

    return imported;
}

} // namespace prosound::core

namespace prosound::core {

bool SetStyleImporter::promoteStyleToVerified(const QString& styFilePath, midi::OperationMode opMode) {
    if (opMode != midi::OperationMode::Laboratory || styFilePath.isEmpty() || !QFile::exists(styFilePath)) {
        return false;
    }
    QFile marker(styFilePath + QStringLiteral(".verified"));
    if (!marker.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }
    marker.write("Verified\n");
    return true;
}

bool SetStyleImporter::demoteStyleToDraft(const QString& styFilePath) {
    if (styFilePath.isEmpty()) {
        return false;
    }
    const QString markerPath = styFilePath + QStringLiteral(".verified");
    if (!QFile::exists(markerPath)) {
        return true;
    }
    return QFile::remove(markerPath);
}

} // namespace prosound::core

namespace prosound::core {

QStringList SetStyleImporter::loadCategoryNames(int targetUserIndex, const QString& projectRootPath) {
    QStringList names;
    for (int i = 1; i <= 16; ++i) {
        names.append(QStringLiteral("Slot %1").arg(i));
    }
    if (targetUserIndex < 0 || targetUserIndex >= 10) {
        return names;
    }
    const QString baseDir = projectRootPath.isEmpty() ? QDir::currentPath() : projectRootPath;
    const QString jsonPath = QStringLiteral("%1/imports/styles/user_%2/categories.json")
                                 .arg(baseDir)
                                 .arg(targetUserIndex + 1);
    QFile f(jsonPath);
    if (!f.open(QIODevice::ReadOnly)) {
        return names;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    const QJsonObject obj = doc.object();
    for (int i = 0; i < 16; ++i) {
        const QString key = QString::number(i);
        if (obj.contains(key)) {
            const QString val = obj.value(key).toString().trimmed();
            if (!val.isEmpty()) {
                names[i] = val;
            }
        }
    }
    return names;
}

bool SetStyleImporter::saveCategoryName(int targetUserIndex, int slotIndex, const QString& name,
                                        const QString& projectRootPath) {
    if (targetUserIndex < 0 || targetUserIndex >= 10 || slotIndex < 0 || slotIndex >= 16) {
        return false;
    }
    const QString baseDir = projectRootPath.isEmpty() ? QDir::currentPath() : projectRootPath;
    const QString dirPath = QStringLiteral("%1/imports/styles/user_%2")
                                .arg(baseDir)
                                .arg(targetUserIndex + 1);
    QDir().mkpath(dirPath);
    const QString jsonPath = dirPath + QStringLiteral("/categories.json");

    QJsonObject obj;
    QFile rf(jsonPath);
    if (rf.open(QIODevice::ReadOnly)) {
        obj = QJsonDocument::fromJson(rf.readAll()).object();
        rf.close();
    }
    obj[QString::number(slotIndex)] = name.trimmed().isEmpty()
        ? QStringLiteral("Slot %1").arg(slotIndex + 1)
        : name.trimmed();

    QFile wf(jsonPath);
    if (!wf.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }
    wf.write(QJsonDocument(obj).toJson(QJsonDocument::Compact));
    return true;
}

} // namespace prosound::core
