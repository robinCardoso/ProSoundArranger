#pragma once

#include "midi/MidiSecurityTypes.hpp"

#include <QFrame>
#include <cstdint>

class QLabel;
class QPushButton;
class QSpinBox;
class QStackedWidget;

namespace prosound::ui {

class AudioView;
class BrowserView;
class KbdSetView;
class MenuView;
class MidiPlayerView;

class LcdPanel : public QFrame {
    Q_OBJECT

public:
    explicit LcdPanel(bool audioBackendAvailable, bool audioInitialized, QWidget* parent = nullptr);

    void setBpmValue(int bpm);
    int bpmValue() const;
    void setBpmFieldFocused(bool focused);
    void setTransposeText(int transpose);
    void setChordText(const QString& chordName);
    void setStyleStateText(const QString& text);
    AudioView* audioView() const noexcept { return audioView_; }
    KbdSetView* kbdSetView() const noexcept { return kbdSetView_; }
    BrowserView* soundBrowser() const noexcept { return soundBrowser_; }
    BrowserView* styleBrowser() const noexcept { return styleBrowser_; }
    MenuView* menuView() const noexcept { return menuView_; }
    MidiPlayerView* midiPlayerView() const noexcept { return midiPlayerView_; }
    void showMidiPlayer();
    void updateTelemetry(std::uint32_t bar, std::uint32_t beat, std::uint8_t varIdx,
                         std::uint32_t lastFrames, std::uint32_t minFrames, std::uint32_t maxFrames,
                         std::uint64_t xruns, int beatsPerBar = 4);

signals:
    void bpmChanged(int bpm);
    void bpmFieldClicked();
    void testToneToggled(bool enabled);
    void operationModeClicked();
    void deviceVerificationClicked();

public slots:
    void setOperationModeBadge(prosound::midi::OperationMode mode);
    void setDeviceVerificationBadge(prosound::midi::DeviceVerificationState state);
    void setSimulationBadge(bool active);

public:
    QLabel* simulationBadge() const noexcept { return simBadge_; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QLabel* octTrLabel_{nullptr};
    QLabel* chordLabel_{nullptr};
    QLabel* statusLabel_{nullptr};
    QLabel* telemetryLabel_{nullptr};
    QSpinBox* bpmSpin_{nullptr};
    QPushButton* testToneButton_{nullptr};
    QPushButton* opModeBadge_{nullptr};
    QPushButton* korgBadge_{nullptr};
    QLabel* simBadge_{nullptr};
    QStackedWidget* lcdStack_{nullptr};
    KbdSetView* kbdSetView_{nullptr};
    AudioView* audioView_{nullptr};
    BrowserView* soundBrowser_{nullptr};
    BrowserView* styleBrowser_{nullptr};
    MenuView* menuView_{nullptr};
    MidiPlayerView* midiPlayerView_{nullptr};
};

} // namespace prosound::ui
