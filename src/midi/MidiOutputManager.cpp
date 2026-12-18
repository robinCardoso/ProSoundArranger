#include "midi/MidiOutputManager.hpp"

#include <algorithm>

namespace prosound::midi {

MidiOutputManager::MidiOutputManager(QObject* parent) : QObject(parent) {
    try {
        midiOut_ = std::make_unique<RtMidiOut>();
    } catch (const RtMidiError& err) {
        lastError_ = QString::fromStdString(err.getMessage());
    }
}

MidiOutputManager::~MidiOutputManager() {
    close();
}

QStringList MidiOutputManager::availablePorts() const {
    std::lock_guard<std::mutex> lock(sendMutex_);
    QStringList ports;
    if (!midiOut_) {
        return ports;
    }
    try {
        const unsigned int count = midiOut_->getPortCount();
        for (unsigned int i = 0; i < count; ++i) {
            ports.append(QString::fromStdString(midiOut_->getPortName(i)));
        }
    } catch (const RtMidiError&) {
    }
    return ports;
}

bool MidiOutputManager::openPort(unsigned int portIndex) {
    close();
    QString errMsg;
    QString openedPort;
    {
        std::lock_guard<std::mutex> lock(sendMutex_);
        if (!midiOut_) {
            lastError_ = "RtMidiOut nao inicializado.";
            errMsg = lastError_;
        } else {
            try {
                const unsigned int count = midiOut_->getPortCount();
                if (portIndex >= count) {
                    lastError_ = "Porta MIDI OUT indisponivel.";
                    errMsg = lastError_;
                } else {
                    currentPortName_ = QString::fromStdString(midiOut_->getPortName(portIndex));
                    midiOut_->openPort(portIndex);
                    isOpen_ = true;
                    lastError_.clear();
                    openedPort = currentPortName_;
                }
            } catch (const RtMidiError& err) {
                lastError_ = QString::fromStdString(err.getMessage());
                isOpen_ = false;
                currentPortName_.clear();
                errMsg = lastError_;
            }
        }
    }
    if (!errMsg.isEmpty()) {
        emit errorOccurred(errMsg);
        return false;
    }
    emit connectionChanged(true, openedPort);
    return true;
}

void MidiOutputManager::close() {
    bool wasOpen = false;
    {
        std::lock_guard<std::mutex> lock(sendMutex_);
        if (midiOut_ && isOpen_) {
            try {
                midiOut_->closePort();
            } catch (const RtMidiError&) {
            }
        }
        wasOpen = isOpen_;
        isOpen_ = false;
        currentPortName_.clear();
    }
    if (wasOpen) {
        emit connectionChanged(false, QString{});
    }
}

bool MidiOutputManager::sendRaw(const std::vector<unsigned char>& msg,
                                MappingTrustStatus trustStatus) {
    if (msg.empty()) {
        return false;
    }

    MidiCommandContext ctx;
    ctx.portName = currentPortName_.toStdString();
    ctx.isSysEx = (msg[0] == 0xF0);
    ctx.channel = ctx.isSysEx ? -1 : static_cast<int>(msg[0] & 0x0F);
    ctx.rawBytes.assign(msg.begin(), msg.end());
    ctx.trustStatus = trustStatus;
    ctx.operationMode = operationMode_;

    std::string rejectReason;
    if (!firewall_.canSend(ctx, &rejectReason)) {
        lastError_ = QString::fromStdString(rejectReason);
        qWarning("[MidiFirewall] Bloqueado: %s", rejectReason.c_str());
        emit commandBlocked(lastError_);
        if (auditLogger_) {
            const QString detail = ctx.isSysEx
                ? QStringLiteral("%1 | %2").arg(lastError_, MidiAuditLogger::summarizeSysEx(ctx.rawBytes))
                : lastError_;
            auditLogger_->logEvent(QStringLiteral("MidiBlocked"), detail, true, operationMode_, trustStatus);
        }
        return false;
    }

    auto dispatchToRtMidi = [this](const std::vector<unsigned char>& packet) {
        std::lock_guard<std::mutex> lock(sendMutex_);
        if (!midiOut_ || !isOpen_ || packet.empty()) {
            return;
        }
        try {
            midiOut_->sendMessage(&packet);
        } catch (const RtMidiError& err) {
            lastError_ = QString::fromStdString(err.getMessage());
        }
    };

    if (ctx.isSysEx) {
        std::string queueErr;
        if (!firewall_.enqueueAndDrainSysEx(ctx.portName, ctx.rawBytes, dispatchToRtMidi, &queueErr)) {
            lastError_ = QString::fromStdString(queueErr);
            qWarning("[MidiFirewall] SysEx rejeitado na fila: %s", queueErr.c_str());
            emit commandBlocked(lastError_);
            if (auditLogger_) {
                auditLogger_->logEvent(
                    QStringLiteral("MidiBlocked"),
                    QStringLiteral("%1 | %2").arg(lastError_, MidiAuditLogger::summarizeSysEx(ctx.rawBytes)),
                    true, operationMode_, trustStatus);
            }
            return false;
        }
        if (auditLogger_ && operationMode_ == OperationMode::Laboratory) {
            auditLogger_->logEvent(
                QStringLiteral("SysExSentLab"),
                MidiAuditLogger::summarizeSysEx(ctx.rawBytes),
                false, operationMode_, trustStatus);
        }
        return true;
    }

    dispatchToRtMidi(msg);
    if (auditLogger_ && operationMode_ == OperationMode::Laboratory) {
        auditLogger_->logEvent(
            QStringLiteral("MidiSentLab"),
            QStringLiteral("ch=%1 len=%2").arg(ctx.channel).arg(ctx.rawBytes.size()),
            false, operationMode_, trustStatus);
    }
    return true;
}

void MidiOutputManager::sendNoteOn(int channel, int note, int velocity) {
    if (channel < 0 || channel >= 16) return;
    sendRaw({
        static_cast<unsigned char>(0x90 | (channel & 0x0F)),
        static_cast<unsigned char>(std::clamp(note, 0, 127)),
        static_cast<unsigned char>(std::clamp(velocity, 0, 127))
    });
}

void MidiOutputManager::sendNoteOff(int channel, int note) {
    if (channel < 0 || channel >= 16) return;
    sendRaw({
        static_cast<unsigned char>(0x80 | (channel & 0x0F)),
        static_cast<unsigned char>(std::clamp(note, 0, 127)),
        0
    });
}

void MidiOutputManager::sendControlChange(int channel, int cc, int value) {
    if (channel < 0 || channel >= 16) return;
    sendRaw({
        static_cast<unsigned char>(0xB0 | (channel & 0x0F)),
        static_cast<unsigned char>(std::clamp(cc, 0, 127)),
        static_cast<unsigned char>(std::clamp(value, 0, 127))
    });
}

void MidiOutputManager::sendProgramChange(int channel, int program) {
    if (channel < 0 || channel >= 16) return;
    sendRaw({
        static_cast<unsigned char>(0xC0 | (channel & 0x0F)),
        static_cast<unsigned char>(std::clamp(program, 0, 127))
    });
}

void MidiOutputManager::sendPitchBend(int channel, int value14Bit) {
    if (channel < 0 || channel >= 16) return;
    const int clamped = std::clamp(value14Bit, 0, 16383);
    sendRaw({
        static_cast<unsigned char>(0xE0 | (channel & 0x0F)),
        static_cast<unsigned char>(clamped & 0x7F),
        static_cast<unsigned char>((clamped >> 7) & 0x7F)
    });
}

void MidiOutputManager::sendBankAndProgram(int channel, int msb, int lsb, int program,
                                           MappingTrustStatus trustStatus) {
    if (channel < 0 || channel >= 16) return;
    if (!sendRaw({static_cast<unsigned char>(0xB0 | (channel & 0x0F)), 0, static_cast<unsigned char>(std::clamp(msb, 0, 127))}, trustStatus)) {
        return;
    }
    sendRaw({static_cast<unsigned char>(0xB0 | (channel & 0x0F)), 32, static_cast<unsigned char>(std::clamp(lsb, 0, 127))}, trustStatus);
    sendRaw({static_cast<unsigned char>(0xC0 | (channel & 0x0F)), static_cast<unsigned char>(std::clamp(program, 0, 127))}, trustStatus);
}

void MidiOutputManager::sendSysEx(const std::vector<unsigned char>& bytes,
                                  MappingTrustStatus trustStatus) {
    if (bytes.empty()) return;
    sendRaw(bytes, trustStatus);
}

} // namespace prosound::midi
