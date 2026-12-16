#pragma once

#include <QWidget>

namespace prosound::core { class MidiLibraryManager; }

class QHBoxLayout;
class QLabel;
class QListWidget;
class QPushButton;
class QSlider;
class QTabWidget;
class QTextEdit;

namespace prosound::ui {

class MidiPlayerView : public QWidget {
    Q_OBJECT

public:
    explicit MidiPlayerView(QWidget* parent = nullptr);
    void setLibraryManager(core::MidiLibraryManager* manager);
    void setPlaybackProgress(double currentSec, double totalSec, int bpm, const QString& lyrics);
    void setOutputTargetState(int targetIndex);

signals:
    void backRequested();
    void loadMidiRequested();
    void midiFileSelected(const QString& filePath);
    void playFileRequested(const QString& filePath);
    void pauseRequested();
    void stopRequested();
    void seekRequested(double ratio);
    void outputTargetSelected(int targetIndex);

private:
    void refreshLibraryAndSetlists();
    QString selectedMidiPath() const;

    core::MidiLibraryManager* libraryManager_{nullptr};
    QHBoxLayout* setlistPillsLayout_{nullptr};
    QWidget* setlistPillsContainer_{nullptr};
    int currentSetlistIdx_{-1};
    QPushButton* playBtn_{nullptr};
    QPushButton* pauseBtn_{nullptr};
    QPushButton* stopBtn_{nullptr};
    QSlider* progressSlider_{nullptr};
    QLabel* timeLabel_{nullptr};
    QLabel* bpmLabel_{nullptr};
    QTabWidget* listTabs_{nullptr};
    QListWidget* songsList_{nullptr};
    QListWidget* setlistList_{nullptr};
    QTextEdit* lyricsView_{nullptr};
    QPushButton* sf2OutBtn_{nullptr};
    QPushButton* korgOutBtn_{nullptr};
};

} // namespace prosound::ui
