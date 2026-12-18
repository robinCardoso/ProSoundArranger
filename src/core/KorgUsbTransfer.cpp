#include "core/KorgUsbTransfer.hpp"

#include "core/KorgStyleModel.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStorageInfo>
#include <QStringList>

#include <algorithm>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace prosound::core {

namespace {

constexpr qint64 kChunk = 1024 * 1024;      // 1 MiB
constexpr qint64 kFreeMargin = 1024 * 1024; // 1 MiB

QString timestampNow() {
    return QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
}

bool isWindowsReservedBase(const QString& base) {
    const QString up = base.toUpper();
    static const char* kReserved[] = {
        "CON", "PRN", "AUX", "NUL",
        "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
        "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};
    for (const char* r : kReserved) {
        if (up == QLatin1String(r)) return true;
    }
    return false;
}

bool hasBadChars(const QString& s) {
    static const QString bad = QStringLiteral("<>:\"/\\|?*");
    for (const QChar c : s) {
        if (c.unicode() < 32 || bad.contains(c)) return true;
    }
    return false;
}

/// Copia src -> dest de forma atomica (dest.part + replace). Cancela/aborta remove o .part.
bool copyFileAtomic(const QString& src, const QString& dest, qint64* bytesCopied, bool* canceled,
                    const std::function<void(qint64, qint64)>& onProgress,
                    const std::function<bool()>& isCanceled,
                    const std::function<bool()>& shouldAbort,
                    QString* error) {
    if (bytesCopied) *bytesCopied = 0;
    if (canceled) *canceled = false;
    QFile in(src);
    if (!in.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("Arquivo de origem nao encontrado ou ilegivel.");
        return false;
    }
    const qint64 total = in.size();
    const QString part = dest + QStringLiteral(".part");
    QFile::remove(part);
    QFile out(part);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = QStringLiteral("Nao foi possivel escrever no destino.");
        return false;
    }
    qint64 done = 0;
    bool failed = false;
    while (true) {
        if (isCanceled && isCanceled()) {
            if (canceled) *canceled = true;
            failed = true;
            break;
        }
        if (shouldAbort && shouldAbort()) {
            if (error) *error = QStringLiteral("Transferencia interrompida (play iniciado ou drive removido).");
            failed = true;
            break;
        }
        const QByteArray buf = in.read(kChunk);
        if (buf.isEmpty()) {
            if (in.error() != QFile::NoError) {
                if (error) *error = QStringLiteral("Falha ao ler o arquivo de origem.");
                failed = true;
            }
            break;
        }
        if (out.write(buf) != buf.size()) {
            if (error) *error = QStringLiteral("Falha ao gravar (drive desconectado ou sem espaco?).");
            failed = true;
            break;
        }
        done += buf.size();
        if (onProgress) onProgress(done, total);
    }
    out.flush();
    const qint64 written = out.size();
    out.close();
    in.close();
    if (failed) {
        QFile::remove(part);
        return false;
    }
    if (written != total) {
        if (error) *error = QStringLiteral("Copia incompleta. Arquivo parcial removido.");
        QFile::remove(part);
        return false;
    }
    bool replaced = false;
#ifdef Q_OS_WIN
    const QString pNative = QDir::toNativeSeparators(part);
    const QString dNative = QDir::toNativeSeparators(dest);
    if (QFile::exists(dest)) {
        replaced = MoveFileExW(reinterpret_cast<const wchar_t*>(pNative.utf16()),
                               reinterpret_cast<const wchar_t*>(dNative.utf16()),
                               MOVEFILE_REPLACE_EXISTING) != 0;
    } else {
        replaced = QFile::rename(part, dest);
    }
#else
    if (QFile::exists(dest)) QFile::remove(dest);
    replaced = QFile::rename(part, dest);
#endif
    if (!replaced) {
        if (error) *error = QStringLiteral("Falha ao finalizar o arquivo no destino.");
        QFile::remove(part);
        return false;
    }
    if (bytesCopied) *bytesCopied = written;
    return true;
}

bool hasKorgMarker(const QDir& root) {
    const QStringList dirs = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& d : dirs) {
        if (d.endsWith(QStringLiteral(".SET"), Qt::CaseInsensitive)) return true;
        if (d.compare(QStringLiteral("STYLE"), Qt::CaseInsensitive) == 0) return true;
    }
    return false;
}

bool isRemovableDrive(const QString& rootPath) {
#ifdef Q_OS_WIN
    const QString native = QDir::toNativeSeparators(rootPath);
    return GetDriveTypeW(reinterpret_cast<const wchar_t*>(native.utf16())) == DRIVE_REMOVABLE;
#else
    return true;
#endif
}

/// Nome de banco normalizado: base + ".STY" (extensao sempre maiuscula).
QString normalizedBankName(const QString& name) {
    QString t = name.trimmed();
    if (t.endsWith(QStringLiteral(".STY"), Qt::CaseInsensitive)) t.chop(4);
    return t + QStringLiteral(".STY");
}

QString findChildDirCaseInsensitive(const QDir& parent, const QString& wanted) {
    const QStringList dirs = parent.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& d : dirs) {
        if (d.compare(wanted, Qt::CaseInsensitive) == 0) return d;
    }
    return QString();
}

bool backupFileTo(const QString& srcPath, const QString& backupDir, QString* err) {
    if (!QFile::exists(srcPath)) return true;
    if (!QDir().mkpath(backupDir)) {
        if (err) *err = QStringLiteral("Nao foi possivel criar a pasta de backup.");
        return false;
    }
    const QString name = QFileInfo(srcPath).fileName();
    QString bakName = name + QStringLiteral(".bak-") + timestampNow();
    QString bakPath = QDir(backupDir).filePath(bakName);
    int n = 2;
    while (QFile::exists(bakPath)) {
        bakPath = QDir(backupDir).filePath(name + QStringLiteral(".bak-") + timestampNow() +
                                           QStringLiteral("-%1").arg(n++));
    }
    if (!QFile::copy(srcPath, bakPath)) {
        if (err) *err = QStringLiteral("Falha ao fazer backup do arquivo atual.");
        return false;
    }
    const QString metaSrc = srcPath + QStringLiteral(".meta.json");
    if (QFile::exists(metaSrc)) {
        QFile::copy(metaSrc, bakPath + QStringLiteral(".meta.json"));
    }
    return true;
}

} // namespace

// -------------------------------------------------------------------------------------------------
// Regras puras
// -------------------------------------------------------------------------------------------------

bool transferMustAbort(bool canTransferNow, bool driveStillPresent) {
    return !canTransferNow || !driveStillPresent;
}

bool canTransfer(midi::OperationMode mode, bool korgPlaying, bool corePlaying, bool midiFilePlaying) {
    if (mode != midi::OperationMode::Laboratory) return false;
    if (korgPlaying || corePlaying || midiFilePlaying) return false;
    return true;
}

QString setFolderNameError(const QString& name) {
    if (name.isEmpty() || name != name.trimmed()) return QStringLiteral("vazio ou com espacos nas bordas");
    if (name.size() > 64) return QStringLiteral("nome muito longo (max. 64)");
    if (hasBadChars(name) || name.contains(QStringLiteral(".."))) {
        return QStringLiteral("caractere nao permitido: .. / \\ : * ? \" < > |");
    }
    if (!name.endsWith(QStringLiteral(".SET"), Qt::CaseInsensitive)) return QStringLiteral("falta o sufixo .SET");
    const QString base = name.left(name.size() - 4);
    if (base.isEmpty()) return QStringLiteral("nome vazio");
    if (base.endsWith(QLatin1Char('.')) || base.endsWith(QLatin1Char(' '))) {
        return QStringLiteral("termina com ponto ou espaco");
    }
    if (isWindowsReservedBase(base)) return QStringLiteral("nome reservado do Windows");
    return QString();
}

bool isValidSetFolderName(const QString& name) {
    return setFolderNameError(name).isEmpty();
}

bool isValidBankFileName(const QString& name) {
    if (name.isEmpty() || name != name.trimmed()) return false;
    if (name.size() > 90) return false;
    if (hasBadChars(name)) return false;
    if (name.contains(QStringLiteral(".."))) return false;
    if (!name.endsWith(QStringLiteral(".STY"), Qt::CaseInsensitive)) return false;
    const QString base = name.left(name.size() - 4);
    if (base.isEmpty()) return false;
    if (base.endsWith(QLatin1Char('.')) || base.endsWith(QLatin1Char(' '))) return false;
    if (isWindowsReservedBase(base)) return false;
    return true;
}

QString setFolderNameWithSuffix(const QString& raw) {
    if (raw.endsWith(QStringLiteral(".SET"), Qt::CaseInsensitive)) return raw;
    return raw + QStringLiteral(".SET");
}

QString nextFreeName(const QString& dirPath, const QString& baseName, const QString& ext) {
    QString e = ext;
    if (!e.startsWith(QLatin1Char('.'))) e.prepend(QLatin1Char('.'));
    const QDir dir(dirPath);
    QSet<QString> existing;
    for (const QString& f : dir.entryList(QDir::Files | QDir::Hidden, QDir::Name)) {
        existing.insert(f.toLower());
    }
    const QString first = baseName + e;
    if (!existing.contains(first.toLower())) return first;
    for (int n = 2; n < 1000; ++n) {
        const QString cand = QStringLiteral("%1 (%2)%3").arg(baseName).arg(n).arg(e);
        if (!existing.contains(cand.toLower())) return cand;
    }
    return first;
}

UsbTransferDrive describeDrive(const QString& rootPath) {
    UsbTransferDrive d;
    QDir dir(rootPath);
    if (!dir.exists()) return d;
    QString clean = QDir::cleanPath(dir.absolutePath());
    if (!clean.endsWith(QLatin1Char('/'))) clean += QLatin1Char('/');
    d.rootPath = clean;
    QString label = clean;
    while (label.endsWith(QLatin1Char('/')) || label.endsWith(QLatin1Char('\\'))) label.chop(1);
    d.label = label;
    const QStorageInfo si(rootPath);
    d.bytesFree = si.isValid() ? si.bytesAvailable() : -1;
    d.bytesTotal = si.isValid() ? si.bytesTotal() : 0;
    d.isRemovable = isRemovableDrive(rootPath);
    d.looksLikeKorg = hasKorgMarker(dir);
    return d;
}

QList<UsbTransferDrive> listUsbDrives() {
    QList<UsbTransferDrive> out;
    const QString sysRoot = QDir::cleanPath(QStorageInfo::root().rootPath());
    const QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes();
    for (const QStorageInfo& v : volumes) {
        if (!v.isValid() || !v.isReady()) continue;
        const QString root = QDir::cleanPath(v.rootPath());
        if (root.compare(sysRoot, Qt::CaseInsensitive) == 0) continue;
        UsbTransferDrive d = describeDrive(root);
        if (d.rootPath.isEmpty()) continue;
        // Somente volume removivel real (DRIVE_REMOVABLE). Disco fixo do PC (C:, D:...)
        // nunca entra, mesmo que tenha pasta *.SET na raiz (R18: D: nao e o Pa700).
        if (!isRemovableDrive(root)) continue;
        out.append(d);
    }
    std::sort(out.begin(), out.end(),
              [](const UsbTransferDrive& a, const UsbTransferDrive& b) { return a.label < b.label; });
    return out;
}

QList<UsbTransferDrive> findKorgDriveCandidates() {
    QList<UsbTransferDrive> out;
    for (const UsbTransferDrive& d : listUsbDrives()) {
        if (d.looksLikeKorg) out.append(d);
    }
    return out;
}

QList<UsbDriveBank> scanDriveBanks(const QString& driveRoot) {
    QList<UsbDriveBank> out;
    QDir root(driveRoot);
    if (!root.exists()) return out;

    auto addStyleDir = [&out](const QString& setFolder, const QDir& styleDir) {
        const QStringList files = styleDir.entryList(
            {QStringLiteral("*.STY"), QStringLiteral("*.sty")}, QDir::Files | QDir::Readable, QDir::Name);
        for (const QString& f : files) {
            UsbDriveBank b;
            b.setFolderName = setFolder;
            b.styFileName = f;
            b.styFilePath = QDir::cleanPath(styleDir.filePath(f));
            b.bankName = QFileInfo(f).completeBaseName();
            KorgStyleBank kb;
            const bool loaded = kb.loadFromFile(b.styFilePath);
            b.styleCount = loaded ? kb.styleSummaries().size() : 0;
            b.readable = loaded && b.styleCount > 0;
            out.append(b);
        }
    };

    QStringList setDirNames;
    const QStringList dirs = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& d : dirs) {
        if (d.endsWith(QStringLiteral(".SET"), Qt::CaseInsensitive)) setDirNames.append(d);
    }

    for (const QString& setFolder : setDirNames) {
        const QDir setDir(root.filePath(setFolder));
        const QString styleSub = findChildDirCaseInsensitive(setDir, QStringLiteral("STYLE"));
        const QDir styleDir = styleSub.isEmpty() ? setDir : QDir(setDir.filePath(styleSub));
        addStyleDir(setFolder, styleDir);
    }
    if (setDirNames.isEmpty()) {
        // drive sem *.SET: considerar a raiz (ou raiz/STYLE) como um SET
        const QString styleSub = findChildDirCaseInsensitive(root, QStringLiteral("STYLE"));
        const QDir styleDir = styleSub.isEmpty() ? root : QDir(root.filePath(styleSub));
        addStyleDir(QString(), styleDir);
    }
    return out;
}

QString driveDestinationPath(const QString& driveRoot, const QString& destSetName,
                             const QString& destFileName) {
    QDir root(driveRoot);
    if (!root.exists()) return QString();
    if (!isValidSetFolderName(destSetName)) return QString();
    if (!isValidBankFileName(destFileName)) return QString();

    QString actualSet = findChildDirCaseInsensitive(root, destSetName);
    if (actualSet.isEmpty()) actualSet = destSetName;
    const QDir setDir(root.filePath(actualSet));

    QString actualStyle = QStringLiteral("STYLE");
    if (setDir.exists()) {
        const QString found = findChildDirCaseInsensitive(setDir, QStringLiteral("STYLE"));
        if (!found.isEmpty()) actualStyle = found;
    }
    const QString stylePath = QDir::cleanPath(setDir.filePath(actualStyle));
    return stylePath + QLatin1Char('/') + normalizedBankName(destFileName);
}

TransferResult sendBankToDrive(const QString& srcBankPath,
                               const QString& driveRoot,
                               const QString& destSetName,
                               const QString& destFileName,
                               CopyConflict conflict,
                               const std::function<void(qint64, qint64)>& onProgress,
                               const std::function<bool()>& isCanceled,
                               const std::function<bool()>& shouldAbort,
                               const std::function<qint64()>& freeBytes) {
    TransferResult r;
    const QFileInfo srcInfo(srcBankPath);
    if (!srcInfo.exists() || !srcInfo.isFile()) {
        r.error = QStringLiteral("Arquivo de origem nao encontrado ou ilegivel.");
        return r;
    }
    const QString setNorm = setFolderNameWithSuffix(destSetName);
    const QString setErr = setFolderNameError(setNorm);
    if (!setErr.isEmpty()) {
        r.error = QStringLiteral("Nome de SET invalido (%1).").arg(setErr);
        return r;
    }
    if (!isValidBankFileName(destFileName)) {
        r.error = QStringLiteral("Nome invalido para banco do KORG (use *.STY, sem \\ / : * ? \" < > |).");
        return r;
    }
    QDir root(driveRoot);
    if (!root.exists()) {
        r.error = QStringLiteral("Drive do KORG nao encontrado.");
        return r;
    }

    const qint64 neededBytes = srcInfo.size() + kFreeMargin;
    const QStorageInfo si(driveRoot);
    const qint64 freeNow = freeBytes ? freeBytes() : (si.isValid() ? si.bytesAvailable() : -1);
    if (freeNow >= 0 && freeNow < neededBytes) {
        r.error = QStringLiteral("Espaco insuficiente no drive (livre: %1 bytes, necessario: %2).")
                      .arg(freeNow)
                      .arg(neededBytes);
        return r;
    }

    QString actualSet = findChildDirCaseInsensitive(root, setNorm);
    const bool setExists = !actualSet.isEmpty();
    if (!setExists) actualSet = setNorm;
    const QString setPath = QDir::cleanPath(root.filePath(actualSet));
    const QDir existingSet(setPath);
    QString actualStyle = findChildDirCaseInsensitive(existingSet, QStringLiteral("STYLE"));
    if (actualStyle.isEmpty()) actualStyle = QStringLiteral("STYLE");
    const QString stylePath = QDir::cleanPath(QDir(setPath).filePath(actualStyle));
    if (!QDir().mkpath(stylePath)) {
        r.error = QStringLiteral("Nao foi possivel criar a pasta STYLE no drive.");
        return r;
    }

    const QString wantedName = normalizedBankName(destFileName);
    const QString destPath = QDir(stylePath).filePath(wantedName);

    // Conflito
    QString finalName = wantedName;
    if (QFile::exists(destPath)) {
        switch (conflict) {
        case CopyConflict::Ask:
            r.conflict = true;
            r.finalFileName = wantedName;
            r.error = QStringLiteral("Ja existe %1 no destino.").arg(wantedName);
            return r;
        case CopyConflict::Cancel:
            r.canceled = true;
            return r;
        case CopyConflict::KeepBoth:
            finalName = nextFreeName(stylePath, QFileInfo(wantedName).completeBaseName(),
                                     QStringLiteral(".STY"));
            break;
        case CopyConflict::Overwrite:
        default:
            break;
        }
    }
    const QString finalPath = QDir(stylePath).filePath(finalName);

    bool canceled = false;
    qint64 copied = 0;
    QString err;
    const bool ok = copyFileAtomic(srcBankPath, finalPath, &copied, &canceled, onProgress, isCanceled,
                                   shouldAbort, &err);
    r.bytesCopied = copied;
    if (!ok) {
        r.canceled = canceled;
        if (!canceled) r.error = err.isEmpty() ? QStringLiteral("Falha ao copiar o arquivo.") : err;
        return r;
    }
    r.ok = true;
    r.finalFileName = finalName;
    return r;
}

QList<ImportedStyleEntry> receiveBankFromDrive(const UsbDriveBank& bank,
                                               const QList<SetStyleEntry>& selected,
                                               const ReceiveOptions& opt) {
    QList<ImportedStyleEntry> received;
    if (!bank.readable) return received;
    if (opt.userIndex < 0 || opt.userIndex >= 10 || opt.slotIndex < 0 || opt.slotIndex >= 16) {
        return received;
    }

    QList<SetStyleEntry> entries = selected;
    if (entries.isEmpty()) {
        const QFileInfo fi(bank.styFilePath);
        const QString styleDirPath = fi.absolutePath();
        QString setDirPath = styleDirPath;
        if (QFileInfo(styleDirPath).fileName().compare(QStringLiteral("STYLE"), Qt::CaseInsensitive) == 0) {
            setDirPath = QDir::cleanPath(QDir(styleDirPath).absoluteFilePath(QStringLiteral("..")));
        }
        const QString absBank = QDir::cleanPath(fi.absoluteFilePath());
        for (const SetBankInfo& b : SetStyleImporter::scanSetDirectory(setDirPath)) {
            if (b.bankName.compare(bank.bankName, Qt::CaseInsensitive) != 0) continue;
            bool sameFile = false;
            for (const SetStyleEntry& e : b.styles) {
                if (QDir::cleanPath(QFileInfo(e.sourceFilePath).absoluteFilePath())
                        .compare(absBank, Qt::CaseInsensitive) == 0) {
                    sameFile = true;
                    break;
                }
            }
            if (sameFile) {
                entries = b.styles;
                break;
            }
        }
    }
    if (entries.isEmpty()) return received;

    const QString baseDir = opt.projectRoot.isEmpty() ? QDir::currentPath() : opt.projectRoot;
    const QString backupRoot = opt.backupBeforeOverwrite
                                   ? baseDir + QStringLiteral("/imports/styles/_backups")
                                   : QString();

    const QString existing = QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                                 .arg(baseDir)
                                 .arg(opt.userIndex + 1)
                                 .arg(opt.slotIndex + 1);

    auto conflictCb = [&opt, &existing](int slotIdx, const QString& existingFile) -> SlotConflictAction {
        if (opt.isCanceled && opt.isCanceled()) return SlotConflictAction::Cancel;
        if (opt.shouldAbort && opt.shouldAbort()) return SlotConflictAction::Cancel;
        switch (opt.conflict) {
        case CopyConflict::Overwrite: return SlotConflictAction::Overwrite;
        case CopyConflict::KeepBoth: return SlotConflictAction::KeepBoth;
        case CopyConflict::Cancel: return SlotConflictAction::Cancel;
        case CopyConflict::Ask:
        default:
            if (opt.onConflict) {
                const SlotConflictAction act = opt.onConflict(slotIdx, existingFile);
                return act;
            }
            return SlotConflictAction::Cancel;
        }
    };

    std::function<void(int, int)> progress = nullptr;
    if (opt.onProgress) {
        progress = [&opt](int done, int total) { opt.onProgress(done, total); };
    }
    std::function<bool()> cancel = nullptr;
    if (opt.isCanceled || opt.shouldAbort) {
        cancel = [&opt]() {
            if (opt.isCanceled && opt.isCanceled()) return true;
            if (opt.shouldAbort && opt.shouldAbort()) return true;
            return false;
        };
    }

    received = SetStyleImporter::importSelectedStyles(entries, opt.userIndex, baseDir, opt.slotIndex,
                                                      conflictCb, backupRoot, progress, cancel, opt.failedNames);
    return received;
}

TransferResult replaceStyleFromDrive(const QString& srcStyPath,
                                     int srcInternalIndex,
                                     const QString& srcStyleName,
                                     const QString& srcBankName,
                                     int srcBpm,
                                     int userIndex,
                                     int slotIndex,
                                     const QString& targetFileName,
                                     const QString& projectRoot,
                                     const std::function<void(qint64, qint64)>& onProgress,
                                     const std::function<bool()>& isCanceled,
                                     const std::function<bool()>& shouldAbort) {
    TransferResult r;
    if (userIndex < 0 || userIndex >= 10 || slotIndex < 0 || slotIndex >= 16) {
        r.error = QStringLiteral("Destino invalido (User/Slot).");
        return r;
    }
    if (!isValidBankFileName(targetFileName)) {
        r.error = QStringLiteral("Nome de arquivo alvo invalido.");
        return r;
    }
    const QFileInfo srcInfo(srcStyPath);
    if (!srcInfo.exists() || !srcInfo.isFile()) {
        r.error = QStringLiteral("Arquivo de origem nao encontrado ou ilegivel.");
        return r;
    }
    const QString baseDir = projectRoot.isEmpty() ? QDir::currentPath() : projectRoot;
    const QString slotDir = QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                                .arg(baseDir)
                                .arg(userIndex + 1)
                                .arg(slotIndex + 1);
    if (!QDir().mkpath(slotDir)) {
        r.error = QStringLiteral("Nao foi possivel criar a pasta do slot.");
        return r;
    }
    const QString targetPath = QDir(slotDir).filePath(normalizedBankName(targetFileName));

    // Backup datado do item atual (+ meta)
    if (QFile::exists(targetPath)) {
        const QString backupDir = QStringLiteral("%1/imports/styles/_backups/user_%2/slot_%3")
                                      .arg(baseDir)
                                      .arg(userIndex + 1)
                                      .arg(slotIndex + 1);
        QString err;
        if (!backupFileTo(targetPath, backupDir, &err)) {
            r.error = err;
            return r;
        }
    }

    bool canceled = false;
    qint64 copied = 0;
    QString err;
    const bool ok = copyFileAtomic(srcStyPath, targetPath, &copied, &canceled, onProgress, isCanceled,
                                   shouldAbort, &err);
    r.bytesCopied = copied;
    if (!ok) {
        r.canceled = canceled;
        if (!canceled) r.error = err.isEmpty() ? QStringLiteral("Falha ao copiar o arquivo.") : err;
        return r;
    }

    QJsonObject meta;
    meta[QStringLiteral("styleName")] = srcStyleName;
    meta[QStringLiteral("bankName")] = srcBankName;
    meta[QStringLiteral("internalIndex")] = srcInternalIndex;
    meta[QStringLiteral("slotIndex")] = slotIndex;
    meta[QStringLiteral("bpm")] = srcBpm;
    meta[QStringLiteral("bpmManual")] = false;
    QFile mf(targetPath + QStringLiteral(".meta.json"));
    if (mf.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        mf.write(QJsonDocument(meta).toJson(QJsonDocument::Compact));
    }

    r.ok = true;
    r.finalFileName = QFileInfo(targetPath).fileName();
    return r;
}

} // namespace prosound::core
