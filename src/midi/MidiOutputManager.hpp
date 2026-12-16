#pragma once

#include "RtMidi.h"

#include <QObject>
#include <QStringList>
#include <memory>
#include <mutex>
#include <vector>

namespace prosound::midi {

/// Manages MIDI output via RtMidiOut and provides thread-safe sending methods
/// for external keyboards (e.g. Korg Pa700 / Pa4X with Local Control Off).
class MidiOutputManager : public QObject {
    Q_OBJECT

public:
    explicit MidiOutputManager(QObject* parent = nullptr);
    ~MidiOutputManager() override;

    QStringList availablePorts() const;
    bool openPort(unsigned int portIndex);
    void close();

    bool isOpen() const noexcept { return isOpen_; }
    QString currentPortName() const { return currentPortName_; }
    QString lastError() const { return lastError_; }

    void sendNoteOn(int channel, int note, int velocity);
    void sendNoteOff(int channel, int note);
    void sendControlChange(int channel, int cc, int value);
    void sendProgramChange(int channel, int program);
    void sendPitchBend(int channel, int value14Bit);
    void sendBankAndProgram(int channel, int msb, int lsb, int program);
    void sendSysEx(const std::vector<unsigned char>& bytes);

signals:
    void connectionChanged(bool connected, const QString& portName);
    void errorOccurred(const QString& message);

private:
    void sendRaw(const std::vector<unsigned char>& msg);

    mutable std::mutex sendMutex_;
    std::unique_ptr<RtMidiOut> midiOut_;
    bool isOpen_{false};
    QString currentPortName_;
    QString lastError_;
};

} // namespace prosound::midi
