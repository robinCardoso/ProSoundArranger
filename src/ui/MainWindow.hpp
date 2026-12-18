#pragma once

#include "midi/MidiSecurityTypes.hpp"
#include "audio/AudioEngine.hpp"
#include "core/ArrangerCore.hpp"
#include "core/KorgStyleModel.hpp"
#include "core/MidiFilePlayer.hpp"
#include "core/MidiLibraryManager.hpp"
#include "core/SoundLibraryController.hpp"

#include <QMainWindow>
#include <QMutex>
#include <QMutexLocker>
#include <array>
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
class QTimer;
}

namespace prosound::ui {

class MixerPanel;
class PadsAuxPanel;
class RegistrationBar;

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
    void setKorgUsbDriveRootsOverride(const QStringList& roots) { korgUsbDriveRootsOverride_ = roots; }
    QStringList simulationLog() const { QMutexLocker lk(&simulationLogMutex_); return simulationLog_; }
    void clearSimulationLog() { QMutexLocker lk(&simulationLogMutex_); simulationLog_.clear(); }

    /// Carrega um .STY Korg no motor (mesmo caminho do browser: parse + setDocument
    /// + botoes de secao + BPM do display). Retorna false se o arquivo nao abrir.
    bool loadKorgStyleFile(const QString& styFilePath, int internalIndex = 0);

    /// Aplica o modo de operacao (LiveShow trava a simulacao; Laboratory libera).
    void setOperationMode(midi::OperationMode next);

    /// Estado real do motor Korg (para automacao/E2E).
    int activeKorgElement() const;
    bool korgPlaying() const;
    /// Automacao/teste: define a voz de uma camada (0=UP1,1=UP2,2=UP3,3=LOW) como
    /// selecao de hardware KORG (Bank+PC) e devolve o nome atual da camada.
    void automationSetVoice(int layer, int msb, int lsb, int program, const QString& name);
    QString automationVoiceName(int layer) const;

protected:
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void updateTelemetry();
    void syncKorgSectionState();

private:
    struct KorgMemorySnapshot {
        struct VoiceSlot {
            bool valid{false};
            int kind{0}; // 1 = hardware KORG (Bank/PC no canal da camada), 2 = library SF2
            int msb{0};
            int lsb{0};
            int program{0};
            QString name;
            int volume{100};
            bool mute{false};
            bool solo{false};
            int octave{0};
        };
        bool valid{false};
        int bpm{120};
        int variation{0};
        std::array<int, 16> volumes{};
        std::array<bool, 16> mute{};
        std::array<bool, 16> solo{};
        bool bassInv{false};
        bool manualBass{false};
        bool syncStop{false};
        bool tempoLock{false};
        bool autoFill{false};
        QString stylePath; ///< ritmo (STY) do slot; vazio = sem ritmo
        int styleIndex{0};
        std::array<VoiceSlot, 4> voices{}; ///< UP1,UP2,UP3,LOWER
    };

    struct VoiceIdentity {
        bool valid{false};
        int kind{0};
        int msb{0};
        int lsb{0};
        int program{0};
        QString name;
    };

    void configureKorgStripForDocument(const core::KorgStyleDocument& doc);
    void setupStyleBrowser();
    void refreshStyleBrowser(int userIdx, int slotIdx);
    void openKorgUsbDialog();
    void openKorgUsbFromSelection(bool send);
    void updateKorgUsbButtons();
    bool korgUsbCanNow() const;
    QString korgUsbBlockReason() const;
    QString slotStylePath(int userIdx, int slotIdx, int absSlot) const;
    void refreshKorgMixerMutes();
    void sendKorgControlProgram(int program, const QString& label);
    KorgMemorySnapshot captureKorgSnapshot() const;
    void applyKorgSnapshot(const KorgMemorySnapshot& s, bool onlyVoices);
    void applyVoicesFromSnapshot(const KorgMemorySnapshot& s);
    void handleRegistrationSlot(int slot0To9);
    void loadRegistrations();
    void saveRegistrations();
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
    core::ChordRecognizer korgChordRecognizer_; ///< acorde do teclado (zona arranjador)
    bool syncStartArmed_{false};
    bool korgStyleLoaded_{false};
    RhythmStrip* rhythmStrip_{nullptr};
    MixerPanel* mixerPanel_{nullptr};
    std::array<bool, 16> midiMixMute_{};
    std::array<bool, 16> midiMixSolo_{};
    bool syncStopEnabled_{false};
    std::array<bool, 128> kbdNotesHeld_{};
    int korgControlChannel_{0}; ///< canal Control (0-based; default 1 = MIDI ch1; 9..16 sao do estilo)
    bool tempoLocked_{false};
    QString currentStylePath_;
    int currentStyleIndex_{0};
    QString previousStylePath_;
    int previousStyleIndex_{0};

    KorgMemorySnapshot memorySnapshot_;
    PadsAuxPanel* padsAuxPanel_{nullptr};
    RegistrationBar* regBar_{nullptr};
    std::array<std::array<KorgMemorySnapshot, 10>, 10> regMemory_{};
    std::array<VoiceIdentity, 4> voiceIdentity_{};
    int currentRegBank_{0};
    bool registrationArmed_{false};
    bool registrationFreeze_{false};
    qint64 lastTapMs_{0};
    int tapCount_{0};
    qint64 tapAccumMs_{0};
    bool simulateNoKorg_{false};
    QTimer* korgUsbButtonsTimer_{nullptr};
    QStringList korgUsbDriveRootsOverride_;
    /// Log de simulacao: escrito pela thread do motor KORG e lido/limpo pela GUI.
    /// R12: protegido por mutex (o motor chama o sender de fora da thread da UI).
    void appendSimulationLog(const QString& line) {
        QMutexLocker lk(&simulationLogMutex_);
        simulationLog_.append(line);
        if (simulationLog_.size() > 4000) simulationLog_.removeFirst();
    }
    QStringList simulationLog_;
    mutable QMutex simulationLogMutex_;
    QTimer* midiPlaybackTimer_{nullptr};
    std::atomic<bool> midiThreadStop_{false};
    std::thread midiSchedulerThread_;
};

} // namespace prosound::ui
