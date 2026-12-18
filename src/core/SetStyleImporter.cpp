#include "SetStyleImporter.hpp"
#include "KorgStyleModel.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace prosound::core {

namespace {

QString copyStamp() {
    return QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
}

/// Copia src -> dest de forma atomica (dest.part + replace).
bool copyFileAtomicQ(const QString& src, const QString& dest) {
    const QString part = dest + QStringLiteral(".part");
    QFile::remove(part);
    if (!QFile::copy(src, part)) {
        QFile::remove(part);
        return false;
    }
    bool ok = false;
#ifdef Q_OS_WIN
    const QString pN = QDir::toNativeSeparators(part);
    const QString dN = QDir::toNativeSeparators(dest);
    if (QFile::exists(dest)) {
        ok = MoveFileExW(reinterpret_cast<const wchar_t*>(pN.utf16()),
                         reinterpret_cast<const wchar_t*>(dN.utf16()),
                         MOVEFILE_REPLACE_EXISTING) != 0;
    } else {
        ok = QFile::rename(part, dest);
    }
#else
    if (QFile::exists(dest)) QFile::remove(dest);
    ok = QFile::rename(part, dest);
#endif
    if (!ok) QFile::remove(part);
    return ok;
}

void backupExisting(const QString& destPath, const QString& backupRootPath, int userIndex, int slotIndex) {
    if (!QFile::exists(destPath)) return;
    const QString dir = QStringLiteral("%1/user_%2/slot_%3")
                            .arg(backupRootPath)
                            .arg(userIndex + 1)
                            .arg(slotIndex + 1);
    if (!QDir().mkpath(dir)) return;
    const QString name = QFileInfo(destPath).fileName();
    QString bak = QDir(dir).filePath(name + QStringLiteral(".bak-") + copyStamp());
    int n = 2;
    while (QFile::exists(bak)) {
        bak = QDir(dir).filePath(name + QStringLiteral(".bak-") + copyStamp() +
                                 QStringLiteral("-%1").arg(n++));
    }
    QFile::copy(destPath, bak);
    const QString meta = destPath + QStringLiteral(".meta.json");
    if (QFile::exists(meta)) QFile::copy(meta, bak + QStringLiteral(".meta.json"));
}

} // namespace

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

        KorgStyleBank korgBank;
        if (korgBank.loadFromFile(fi.absoluteFilePath())) {
            for (const auto& s : korgBank.styleSummaries()) {
                SetStyleEntry entry;
                entry.bankName = bank.bankName;
                entry.styleName = s.name;
                entry.sourceFilePath = fi.absoluteFilePath();
                entry.internalIndex = s.internalIndex;
                entry.bpm = s.tempoBpm;
                entry.variationsSummary = s.variationsSummary;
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
    const std::function<SlotConflictAction(int slotIndex, const QString& existingFile)>& onConflict,
    const QString& backupRootPath,
    const std::function<void(int done, int total)>& onProgress,
    const std::function<bool()>& isCanceled,
    QStringList* failedNames) {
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

    const int totalCount = selected.size();
    int doneCount = 0;
    for (const auto& item : selected) {
        if (isCanceled && isCanceled()) {
            break;
        }
        const QFileInfo srcInfo(item.sourceFilePath);
        if (!srcInfo.exists() || !srcInfo.isFile()) {
            if (failedNames) failedNames->append(item.styleName);
            ++doneCount;
            if (onProgress) onProgress(doneCount, totalCount);
            continue;
        }

        QString safeName = item.styleName.trimmed();
        safeName.replace(QLatin1Char('/'), QLatin1Char('_'));
        safeName.replace(QLatin1Char('\\'), QLatin1Char('_'));
        safeName.replace(QLatin1Char(':'), QLatin1Char('_'));
        if (safeName.isEmpty()) {
            safeName = srcInfo.completeBaseName();
        }
        QString destFileName = safeName + QStringLiteral(".STY");
        QString destPath = destDir.filePath(destFileName);

        if (QFile::exists(destPath)) {
            SlotConflictAction action = SlotConflictAction::Overwrite;
            if (onConflict) {
                action = onConflict(startSlot, destFileName);
            }
            if (action == SlotConflictAction::Cancel) {
                break;
            }
            if (action == SlotConflictAction::Skip) {
                ++doneCount;
                if (onProgress) onProgress(doneCount, totalCount);
                continue;
            }
            if (action == SlotConflictAction::KeepBoth) {
                // proximo nome livre: "NOME (2).STY", "NOME (3).STY"...
                QString base = safeName;
                for (int n = 2; n < 1000; ++n) {
                    const QString cand = QStringLiteral("%1 (%2).STY").arg(base).arg(n);
                    if (!QFile::exists(destDir.filePath(cand))) {
                        destFileName = cand;
                        destPath = destDir.filePath(cand);
                        break;
                    }
                }
            } else {
                // Overwrite: backup datado antes de substituir (quando pedido)
                if (!backupRootPath.isEmpty()) {
                    backupExisting(destPath, backupRootPath, targetUserIndex, startSlot);
                }
            }
        }

        if (QFileInfo(destPath).absoluteFilePath() != srcInfo.absoluteFilePath()) {
            if (!copyFileAtomicQ(srcInfo.absoluteFilePath(), destPath)) {
                if (failedNames) failedNames->append(item.styleName);
                ++doneCount;
                if (onProgress) onProgress(doneCount, totalCount);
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
        meta[QStringLiteral("bpm")] = item.bpm;
        meta[QStringLiteral("bpmManual")] = false;
        QFile metaFile(destPath + QStringLiteral(".meta.json"));
        if (metaFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
            metaFile.write(QJsonDocument(meta).toJson(QJsonDocument::Compact));
        }

        imported.append(out);
        ++doneCount;
        if (onProgress) onProgress(doneCount, totalCount);
    }

    return imported;
}

} // namespace prosound::core

namespace prosound::core {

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
