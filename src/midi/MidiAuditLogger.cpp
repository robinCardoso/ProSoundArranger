#include "MidiAuditLogger.hpp"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QStandardPaths>
#include <QThread>

namespace prosound::midi {

namespace {

QString defaultAuditLogPath() {
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (base.isEmpty()) {
        base = QDir::tempPath();
    }
    return base + QStringLiteral("/midi_audit.jsonl");
}

const char* operationModeToString(OperationMode mode) noexcept {
    return (mode == OperationMode::Laboratory) ? "Laboratory" : "LiveShow";
}

const char* trustStatusToString(MappingTrustStatus status) noexcept {
    switch (status) {
        case MappingTrustStatus::Verified:   return "Verified";
        case MappingTrustStatus::Deprecated: return "Deprecated";
        case MappingTrustStatus::Draft:
        default:                             return "Draft";
    }
}

} // namespace

MidiAuditLogger::MidiAuditLogger(QString logFilePath, qint64 maxFileBytes, QObject* parent)
    : QObject(parent)
    , logFilePath_(logFilePath.isEmpty() ? defaultAuditLogPath() : std::move(logFilePath))
    , maxFileBytes_(maxFileBytes > 0 ? maxFileBytes : 1024 * 1024) {}

QString MidiAuditLogger::summarizeSysEx(const std::vector<std::uint8_t>& bytes) {
    const QByteArray raw(reinterpret_cast<const char*>(bytes.data()),
                         static_cast<int>(bytes.size()));
    const QByteArray hash = QCryptographicHash::hash(raw, QCryptographicHash::Sha256).toHex().left(12);
    return QStringLiteral("SysEx(len=%1, sha256=%2)")
        .arg(bytes.size())
        .arg(QString::fromLatin1(hash));
}

void MidiAuditLogger::logEvent(const QString& action,
                               const QString& detail,
                               bool blocked,
                               OperationMode opMode,
                               MappingTrustStatus trustStatus) {
    QJsonObject obj;
    obj[QStringLiteral("timestamp")] = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    obj[QStringLiteral("action")] = action;
    obj[QStringLiteral("detail")] = detail;
    obj[QStringLiteral("blocked")] = blocked;
    obj[QStringLiteral("operationMode")] = QString::fromLatin1(operationModeToString(opMode));
    obj[QStringLiteral("trustStatus")] = QString::fromLatin1(trustStatusToString(trustStatus));

    const QByteArray line = QJsonDocument(obj).toJson(QJsonDocument::Compact) + '\n';

    // Best-effort assíncrono: não trava a thread de envio MIDI se houver event loop;
    // caso não haja thread/loop ativo, escreve direto de forma segura.
    if (thread() && thread()->isRunning()) {
        QMetaObject::invokeMethod(this, [this, line]() {
            writeLineInternal(line);
        }, Qt::QueuedConnection);
    } else {
        writeLineInternal(line);
    }
}

void MidiAuditLogger::flush() {
    std::lock_guard<std::mutex> lock(fileMutex_);
}

void MidiAuditLogger::writeLineInternal(const QByteArray& jsonLine) {
    std::lock_guard<std::mutex> lock(fileMutex_);
    const QFileInfo fi(logFilePath_);
    QDir().mkpath(fi.absolutePath());

    rotateIfNeeded();

    QFile file(logFilePath_);
    if (file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        file.write(jsonLine);
    }
}

void MidiAuditLogger::rotateIfNeeded() {
    QFileInfo fi(logFilePath_);
    if (!fi.exists() || fi.size() < maxFileBytes_) {
        return;
    }
    const QString backupPath = logFilePath_ + QStringLiteral(".1");
    QFile::remove(backupPath);
    QFile::rename(logFilePath_, backupPath);
}

} // namespace prosound::midi
