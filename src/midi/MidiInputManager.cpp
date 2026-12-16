#include "midi/MidiInputManager.hpp"
#include "RtMidi.h"

#include <QMetaObject>

namespace prosound::midi {

MidiInputManager::MidiInputManager(QObject* parent) : QObject(parent) {
    try {
        midiIn_ = std::make_unique<RtMidiIn>();
    } catch (const RtMidiError& err) {
        lastError_ = QString::fromStdString(err.getMessage());
    }
}

MidiInputManager::~MidiInputManager() {
    close();
}

QStringList MidiInputManager::availablePorts() const {
    QStringList ports;
    if (!midiIn_) {
        return ports;
    }
    try {
        const unsigned int count = midiIn_->getPortCount();
        for (unsigned int i = 0; i < count; ++i) {
            ports.append(QString::fromStdString(midiIn_->getPortName(i)));
        }
    } catch (const RtMidiError&) {
    }
    return ports;
}

bool MidiInputManager::openPort(unsigned int portIndex) {
    close();
    if (!midiIn_) {
        lastError_ = "RtMidiIn nao inicializado.";
        emit errorOccurred(lastError_);
        return false;
    }
    try {
        const unsigned int count = midiIn_->getPortCount();
        if (portIndex >= count) {
            lastError_ = "Porta MIDI indisponivel.";
            emit errorOccurred(lastError_);
            return false;
        }
        currentPortName_ = QString::fromStdString(midiIn_->getPortName(portIndex));
        midiIn_->openPort(portIndex);
        midiIn_->ignoreTypes(false, true, true);
        midiIn_->setCallback(&MidiInputManager::rtMidiCallback, this);
        isOpen_ = true;
        lastError_.clear();
        emit connectionChanged(true, currentPortName_);
        return true;
    } catch (const RtMidiError& err) {
        lastError_ = QString::fromStdString(err.getMessage());
        isOpen_ = false;
        currentPortName_.clear();
        emit errorOccurred(lastError_);
        return false;
    }
}

void MidiInputManager::close() {
    if (midiIn_ && isOpen_) {
        try {
            midiIn_->cancelCallback();
            midiIn_->closePort();
        } catch (const RtMidiError&) {
        }
    }
    const bool wasOpen = isOpen_;
    isOpen_ = false;
    currentPortName_.clear();
    if (wasOpen) {
        emit connectionChanged(false, QString{});
    }
}

void MidiInputManager::injectRawMessage(const std::vector<unsigned char>& message) {
    handleRawBytes(message, false);
}

void MidiInputManager::rtMidiCallback(double /*deltatime*/, std::vector<unsigned char>* message, void* userData) {
    auto* self = static_cast<MidiInputManager*>(userData);
    if (self && message) {
        self->handleRawBytes(*message, true);
    }
}

void MidiInputManager::handleRawBytes(const std::vector<unsigned char>& message, bool queued) {
    if (message.empty()) {
        return;
    }

    if (message[0] == 0xF0) {
        QByteArray sysex(reinterpret_cast<const char*>(message.data()), static_cast<int>(message.size()));
        if (queued) {
            QMetaObject::invokeMethod(this, [this, sysex]() {
                emit sysExReceived(sysex);
            }, Qt::QueuedConnection);
        } else {
            emit sysExReceived(sysex);
        }
        return;
    }

    if (message.size() >= 2 && (message[0] & 0xF0) == 0xC0) {
        const int ch = static_cast<int>(message[0] & 0x0F);
        const int prog = static_cast<int>(message[1] & 0x7F);
        if (queued) {
            QMetaObject::invokeMethod(this, [this, ch, prog]() {
                emit programChangeReceived(ch, prog);
            }, Qt::QueuedConnection);
        } else {
            emit programChangeReceived(ch, prog);
        }
        return;
    }
    if (message.size() < 3) {
        return; // Ignore incomplete/invalid channel messages
    }
    const std::uint8_t status = message[0];
    const std::uint8_t type = status & 0xF0;
    const std::uint8_t channel = status & 0x0F;
    const std::uint8_t d1 = message[1] & 0x7F;
    const std::uint8_t d2 = message[2] & 0x7F;

    if (type == 0x90) {
        if (d2 == 0) {
            if (queued) {
                QMetaObject::invokeMethod(this, [this, channel, d1]() {
                    emit noteOffReceived(channel, d1);
                }, Qt::QueuedConnection);
            } else {
                emit noteOffReceived(channel, d1);
            }
        } else {
            if (queued) {
                QMetaObject::invokeMethod(this, [this, channel, d1, d2]() {
                    emit noteOnReceived(channel, d1, d2);
                }, Qt::QueuedConnection);
            } else {
                emit noteOnReceived(channel, d1, d2);
            }
        }
    } else if (type == 0x80) {
        if (queued) {
            QMetaObject::invokeMethod(this, [this, channel, d1]() {
                emit noteOffReceived(channel, d1);
            }, Qt::QueuedConnection);
        } else {
            emit noteOffReceived(channel, d1);
        }
    } else if (type == 0xB0) {
        const int ch = static_cast<int>(channel);
        const int cc = static_cast<int>(d1);
        const int val = static_cast<int>(d2);
        if (queued) {
            QMetaObject::invokeMethod(this, [this, ch, cc, val]() {
                emit controlChangeReceived(ch, cc, val);
            }, Qt::QueuedConnection);
        } else {
            emit controlChangeReceived(ch, cc, val);
        }
    } else if (type == 0xE0) {
        const int ch = static_cast<int>(channel);
        const int val14 = static_cast<int>(d1 | (static_cast<std::uint16_t>(d2) << 7));
        if (queued) {
            QMetaObject::invokeMethod(this, [this, ch, val14]() {
                emit pitchBendReceived(ch, val14);
            }, Qt::QueuedConnection);
        } else {
            emit pitchBendReceived(ch, val14);
        }
    }
}

} // namespace prosound::midi
