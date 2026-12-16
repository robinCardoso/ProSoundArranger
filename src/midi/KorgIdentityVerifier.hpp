#pragma once

#include "MidiAuditLogger.hpp"
#include "MidiSecurityTypes.hpp"

#include <QByteArray>
#include <QObject>
#include <QTimer>
#include <cstdint>
#include <functional>
#include <vector>

namespace prosound::midi {

/// Verificador assíncrono de identidade MIDI (Universal Non-Realtime Identity Request/Reply).
/// Não altera UI e não bloqueia envios nesta etapa; apenas expõe state() e verificationChanged().
class KorgIdentityVerifier : public QObject {
    Q_OBJECT

public:
    using SysExSender = std::function<void(const std::vector<std::uint8_t>&)>;

    explicit KorgIdentityVerifier(SysExSender sender,
                                  int timeoutMs = 800,
                                  int maxRetries = 2,
                                  QObject* parent = nullptr);

    DeviceVerificationState state() const noexcept { return state_; }
    void setAuditLogger(MidiAuditLogger* logger) noexcept { auditLogger_ = logger; }

    /// Deve ser chamado quando a porta MIDI de saída é aberta.
    void onPortOpened();

    /// Deve ser chamado quando a porta MIDI de saída é fechada.
    void onPortClosed();

public slots:
    void onSysExReceived(const QByteArray& data);

signals:
    void verificationChanged(prosound::midi::DeviceVerificationState newState);

private slots:
    void onTimeout();

private:
    void setState(DeviceVerificationState newState);
    void sendIdentityRequest();

    SysExSender sender_;
    int timeoutMs_;
    int maxRetries_;
    int retriesRemaining_{0};
    DeviceVerificationState state_{DeviceVerificationState::Disconnected};
    QTimer timer_;
    MidiAuditLogger* auditLogger_{nullptr};
};

} // namespace prosound::midi
