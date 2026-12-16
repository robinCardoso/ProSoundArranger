#pragma once

#include "RtMidi.h"

#include <QByteArray>
#include <QObject>
#include <QStringList>
#include <cstdint>
#include <memory>
#include <vector>

namespace prosound::midi {

/// Manages MIDI input via RtMidi and forwards Note On/Off events safely to the Qt thread.
class MidiInputManager : public QObject {
    Q_OBJECT

public:
    explicit MidiInputManager(QObject* parent = nullptr);
    ~MidiInputManager() override;

    QStringList availablePorts() const;
    bool openPort(unsigned int portIndex);
    void close();

    bool isOpen() const noexcept { return isOpen_; }
    QString currentPortName() const { return currentPortName_; }
    QString lastError() const { return lastError_; }

    /// Injectable entry point for automated tests (simulates raw MIDI bytes).
    void injectRawMessage(const std::vector<unsigned char>& message);

signals:
    void noteOnReceived(std::uint8_t channel, std::uint8_t note, std::uint8_t velocity);
    void noteOffReceived(std::uint8_t channel, std::uint8_t note);
    void controlChangeReceived(int channel, int cc, int value);
    void programChangeReceived(int channel, int program);
    void pitchBendReceived(int channel, int value);
    void sysExReceived(const QByteArray& data);
    void connectionChanged(bool connected, const QString& portName);
    void errorOccurred(const QString& message);

private:
    static void rtMidiCallback(double deltatime, std::vector<unsigned char>* message, void* userData);
    void handleRawBytes(const std::vector<unsigned char>& message, bool queued);

    std::unique_ptr<RtMidiIn> midiIn_;
    bool isOpen_{false};
    QString currentPortName_;
    QString lastError_;
};

} // namespace prosound::midi
