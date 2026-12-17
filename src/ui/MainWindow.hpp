#pragma once

#include "audio/AudioEngine.hpp"
#include "core/ArrangerCore.hpp"
#include "core/KorgStyleModel.hpp"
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
class RhythmStrip;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(core::ArrangerCore& core, audio::AudioEngine& audio, QWidget* parent = nullptr);
    ~MainWindow() override;

    // Modo Simulacao (START sem Korg): roda o motor e loga, sem audio/SysEx.
    bool simulateNoKorg() const noexcept { return simulateNoKorg_; }
    void setSimulateNoKorg(bool enabled);
    QStringList simulationLog() const { return simulationLog_; }
    void clearSimulationLog() { simulationLog_.clear(); }

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void updateTelemetry();
    void syncKorgSectionState();

private:
    void configureKorgStripForDocument(const core::KorgStyleDocument& doc);
    static QString korgElementName(int elementId);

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
    QTimer* sectionSyncTimer_{nullptr};
    int lastAppliedKorgElement_{-1};
    int korgPendingElement_{-1};
    int korgPendingTicks_{0};
    RhythmStrip* rhythmStrip_{nullptr};
    bool simulateNoKorg_{false};
    QStringList simulationLog_;
    QTimer* midiPlaybackTimer_{nullptr};
    std::atomic<bool> midiThreadStop_{false};
    std::thread midiSchedulerThread_;
};

} // namespace prosound::ui
