#pragma once

#include "audio/AudioEngine.hpp"
#include "core/ArrangerCore.hpp"
#include "core/MidiFilePlayer.hpp"
#include "core/MidiLibraryManager.hpp"
#include "core/SoundLibraryController.hpp"

#include <QMainWindow>
#include <atomic>
#include <memory>
#include <thread>

class QGraphicsScene;
class QGraphicsView;
class QTimer;

namespace prosound::audio {
class SoundFontSource;
}
namespace prosound::core {
class KorgMidiStylePlayer;
class SoundCatalog;
}
namespace prosound::midi {
class MidiInputManager;
class MidiOutputManager;
class KorgMidiRouter;
}

namespace prosound::ui {

class LcdPanel;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(core::ArrangerCore& core, audio::AudioEngine& audio, QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void updateTelemetry();

private:
    core::ArrangerCore& core_;
    audio::AudioEngine& audio_;

    LcdPanel* lcdPanel_{nullptr};
    midi::MidiInputManager* midiInput_{nullptr};
    midi::MidiOutputManager* midiOutput_{nullptr};
    std::shared_ptr<core::KorgMidiStylePlayer> korgStylePlayer_;
    midi::KorgMidiRouter* korgRouter_{nullptr};
    std::unique_ptr<core::SoundLibraryController> libraryController_;
    std::unique_ptr<core::MidiLibraryManager> midiLibraryManager_;
    std::unique_ptr<core::MidiFilePlayer> midiFilePlayer_;
    QGraphicsScene* scene_{nullptr};
    QGraphicsView* view_{nullptr};
    QTimer* telemetryTimer_{nullptr};
    QTimer* midiPlaybackTimer_{nullptr};
    std::atomic<bool> midiThreadStop_{false};
    std::thread midiSchedulerThread_;
};

} // namespace prosound::ui
