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
    std::lock_guard<std::mutex> lock(sendMutex_);
    if (!midiOut_) {
        lastError_ = "RtMidiOut nao inicializado.";
        emit errorOccurred(lastError_);
        return false;
    }
    try {
        const unsigned int count = midiOut_->getPortCount();
        if (portIndex >= count) {
            lastError_ = "Porta MIDI OUT indisponivel.";
            emit errorOccurred(lastError_);
            return false;
        }
        currentPortName_ = QString::fromStdString(midiOut_->getPortName(portIndex));
        midiOut_->openPort(portIndex);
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

void MidiOutputManager::sendRaw(const std::vector<unsigned char>& msg) {
    std::lock_guard<std::mutex> lock(sendMutex_);
    if (!midiOut_ || !isOpen_ || msg.empty()) {
        return;
    }
    try {
        midiOut_->sendMessage(&msg);
    } catch (const RtMidiError& err) {
        lastError_ = QString::fromStdString(err.getMessage());
    }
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

void MidiOutputManager::sendBankAndProgram(int channel, int msb, int lsb, int program) {
    if (channel < 0 || channel >= 16) return;
    sendControlChange(channel, 0, msb);
    sendControlChange(channel, 32, lsb);
    sendProgramChange(channel, program);
}

void MidiOutputManager::sendSysEx(const std::vector<unsigned char>& bytes) {
    if (bytes.empty()) return;
    sendRaw(bytes);
}

} // namespace prosound::midi
