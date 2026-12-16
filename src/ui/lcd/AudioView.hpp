#pragma once

#include "audio/AudioEngine.hpp"

#include <QPair>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QComboBox;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;

namespace prosound::ui {

/// Modular Audio & MIDI settings view inside the LCD (3 sub-tabs, zero inline QSS).
class AudioView : public QWidget {
    Q_OBJECT

public:
    explicit AudioView(QWidget* parent = nullptr);

    void setMidiPorts(const QStringList& ports);
    void setMidiConnectionState(bool connected, const QString& portName);
    void setMidiError(const QString& errorText);

    void setMidiOutPorts(const QStringList& ports);
    void setMidiOutConnectionState(bool connected, const QString& portName);
    void setMidiOutError(const QString& errorText);

    void setAudioDevices(const QStringList& devices);
    void setAudioStatus(audio::AudioStatus status, const QString& detail, double estimatedLatencyMs);
    void setSf2BackendState(int backendIndex, bool fluidSynthAvailable);
    void setOutputTargetState(int targetIndex);
    void appendMidiMonitor(const QString& text, bool isSysEx);
    void setSysExMappings(const QVector<QPair<QString, QString>>& mappings);

signals:
    void refreshMidiPortsRequested();
    void connectMidiPortRequested(unsigned int portIndex);
    void disconnectMidiRequested();

    void refreshMidiOutPortsRequested();
    void connectMidiOutPortRequested(unsigned int portIndex);
    void disconnectMidiOutRequested();

    void audioBackendSelected(audio::AudioBackend backend);
    void refreshAudioDevicesRequested(audio::AudioBackend backend);
    void applyAudioConfigRequested(const audio::AudioConfig& config);
    void sf2BackendSelected(int backendIndex);
    void outputTargetSelected(int targetIndex);
    void sysExLearned(const QString& actionId, const QString& hexPattern);
    void sysExMappingDeleteRequested(const QString& actionId);
    void backRequested();

private:
    QStackedWidget* subTabStack_{nullptr};

    QComboBox* midiPortCombo_{nullptr};
    QPushButton* connectBtn_{nullptr};
    QLabel* midiStatusLabel_{nullptr};

    QComboBox* midiOutPortCombo_{nullptr};
    QPushButton* connectOutBtn_{nullptr};
    QLabel* midiOutStatusLabel_{nullptr};

    QComboBox* backendCombo_{nullptr};
    QComboBox* audioDeviceCombo_{nullptr};
    QComboBox* sampleRateCombo_{nullptr};
    QComboBox* bufferSizeCombo_{nullptr};
    QLabel* audioStatusLabel_{nullptr};
    QLabel* latencyLabel_{nullptr};
    QPushButton* tsfBackendBtn_{nullptr};
    QPushButton* fluidBackendBtn_{nullptr};
    QPushButton* internalTargetBtn_{nullptr};
    QPushButton* externalKorgBtn_{nullptr};

    QPlainTextEdit* midiMonitorLog_{nullptr};
    QComboBox* learnActionCombo_{nullptr};
    QPushButton* captureSysExBtn_{nullptr};
    QListWidget* sysExMappingsList_{nullptr};
};

} // namespace prosound::ui
