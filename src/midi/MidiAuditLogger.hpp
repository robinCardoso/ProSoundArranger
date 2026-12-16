#pragma once

#include "MidiSecurityTypes.hpp"

#include <QByteArray>
#include <QObject>
#include <QString>
#include <cstdint>
#include <mutex>
#include <vector>

namespace prosound::midi {

/// Logger de auditoria MIDI em formato JSONL (best-effort, não bloqueante).
/// Grava em AppDataLocation (ou caminho customizado em testes) com rotação por tamanho.
class MidiAuditLogger : public QObject {
    Q_OBJECT

public:
    explicit MidiAuditLogger(QString logFilePath = QString(),
                             qint64 maxFileBytes = 1024 * 1024, // 1 MB default
                             QObject* parent = nullptr);

    QString logFilePath() const { return logFilePath_; }

    /// Gera resumo seguro de um SysEx (tamanho + hash SHA-256 curto), sem expor payload completo.
    static QString summarizeSysEx(const std::vector<std::uint8_t>& bytes);

    /// Registra um evento de auditoria de forma assíncrona (best-effort).
    void logEvent(const QString& action,
                  const QString& detail,
                  bool blocked,
                  OperationMode opMode,
                  MappingTrustStatus trustStatus);

    /// Força escrita imediata (útil em testes).
    void flush();

private:
    void writeLineInternal(const QByteArray& jsonLine);
    void rotateIfNeeded();

    QString logFilePath_;
    qint64 maxFileBytes_;
    std::mutex fileMutex_;
};

} // namespace prosound::midi
