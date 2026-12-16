#include "KorgIdentityVerifier.hpp"
#include "MidiFirewall.hpp"

namespace prosound::midi {

namespace {
const std::vector<std::uint8_t> kIdentityRequest = {0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7};

const char* verificationStateToString(DeviceVerificationState st) noexcept {
    switch (st) {
        case DeviceVerificationState::Disconnected:       return "Disconnected";
        case DeviceVerificationState::PortOpenUnverified: return "PortOpenUnverified";
        case DeviceVerificationState::VerifiedKorgGeneric:return "VerifiedKorgGeneric";
        case DeviceVerificationState::VerifiedKorgPa700:  return "VerifiedKorgPa700";
        case DeviceVerificationState::VerifiedKorgPa4X:   return "VerifiedKorgPa4X";
    }
    return "PortOpenUnverified";
}
} // namespace

KorgIdentityVerifier::KorgIdentityVerifier(SysExSender sender,
                                           int timeoutMs,
                                           int maxRetries,
                                           QObject* parent)
    : QObject(parent)
    , sender_(std::move(sender))
    , timeoutMs_(timeoutMs)
    , maxRetries_(maxRetries) {
    timer_.setSingleShot(true);
    connect(&timer_, &QTimer::timeout, this, &KorgIdentityVerifier::onTimeout);
}

void KorgIdentityVerifier::onPortOpened() {
    timer_.stop();
    retriesRemaining_ = maxRetries_;
    setState(DeviceVerificationState::PortOpenUnverified);
    sendIdentityRequest();
    timer_.start(timeoutMs_);
}

void KorgIdentityVerifier::onPortClosed() {
    timer_.stop();
    retriesRemaining_ = 0;
    setState(DeviceVerificationState::Disconnected);
}

void KorgIdentityVerifier::onSysExReceived(const QByteArray& data) {
    if (state_ == DeviceVerificationState::Disconnected) {
        return;
    }
    std::vector<std::uint8_t> bytes(data.begin(), data.end());
    const DeviceVerificationState parsed = MidiFirewall::parseIdentityReply(bytes);
    if (auditLogger_) {
        auditLogger_->logEvent(
            QStringLiteral("IdentityReplyReceived"),
            QStringLiteral("%1 -> %2").arg(MidiAuditLogger::summarizeSysEx(bytes),
                                           QString::fromLatin1(verificationStateToString(parsed))),
            false, OperationMode::LiveShow, MappingTrustStatus::Verified);
    }
    if (parsed == DeviceVerificationState::VerifiedKorgGeneric ||
        parsed == DeviceVerificationState::VerifiedKorgPa700 ||
        parsed == DeviceVerificationState::VerifiedKorgPa4X) {
        timer_.stop();
        retriesRemaining_ = 0;
        setState(parsed);
    }
}

void KorgIdentityVerifier::onTimeout() {
    if (state_ != DeviceVerificationState::PortOpenUnverified) {
        return;
    }
    if (retriesRemaining_ > 0) {
        --retriesRemaining_;
        sendIdentityRequest();
        timer_.start(timeoutMs_);
    }
}

void KorgIdentityVerifier::setState(DeviceVerificationState newState) {
    if (state_ == newState) {
        return;
    }
    state_ = newState;
    if (auditLogger_) {
        auditLogger_->logEvent(
            QStringLiteral("VerificationStateChanged"),
            QString::fromLatin1(verificationStateToString(state_)),
            false, OperationMode::LiveShow, MappingTrustStatus::Verified);
    }
    emit verificationChanged(state_);
}

void KorgIdentityVerifier::sendIdentityRequest() {
    if (sender_) {
        sender_(kIdentityRequest);
        if (auditLogger_) {
            auditLogger_->logEvent(
                QStringLiteral("IdentityRequestSent"),
                MidiAuditLogger::summarizeSysEx(kIdentityRequest),
                false, OperationMode::LiveShow, MappingTrustStatus::Verified);
        }
    }
}

} // namespace prosound::midi
