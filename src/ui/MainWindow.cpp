#include "ui/MainWindow.hpp"
#include "ui/GraphicsComboHelper.hpp"
#include "ui/ThemeLoader.hpp"
#include "audio/SoundFontSource.hpp"
#include "core/SoundCatalog.hpp"
#include "midi/MidiInputManager.hpp"
#include "midi/MidiOutputManager.hpp"
#include "midi/KorgMidiRouter.hpp"
#include <QFileDialog>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include "core/KorgMidiStylePlayer.hpp"
#include "core/StyleStartGate.hpp"
#include "core/SetStyleImporter.hpp"
#include "ui/dialogs/DeviceVerificationDialog.hpp"
#include "ui/dialogs/OperationModeDialog.hpp"
#include "ui/dialogs/PresetPickerDialog.hpp"
#include "ui/dialogs/SetStyleImportDialog.hpp"
#include "ui/lcd/AudioView.hpp"
#include "ui/lcd/BrowserView.hpp"
#include "ui/lcd/KbdSetView.hpp"
#include "ui/lcd/LcdPanel.hpp"
#include "ui/lcd/MenuView.hpp"
#include "ui/lcd/MidiPlayerView.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QPushButton>
#include <QFileInfo>
#include <QInputDialog>
#include <QMessageBox>
#include <QMetaObject>
#include <QStandardPaths>
#include <QThread>
#include "ui/widgets/MixerPanel.hpp"
#include "ui/widgets/PadsAuxPanel.hpp"
#include "ui/widgets/RegistrationBar.hpp"
#include "ui/widgets/RhythmStrip.hpp"

#include <QFrame>
#include <QGraphicsProxyWidget>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QScreen>
#include <QShortcut>
#include <QSizePolicy>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

namespace prosound::ui {

MainWindow::MainWindow(core::ArrangerCore& core, audio::AudioEngine& audio, QWidget* parent)
    : QMainWindow(parent), core_(core), audio_(audio) {
    setWindowTitle("ProSound Arranger");
    if (const QScreen* screen = QGuiApplication::primaryScreen()) {
        const QRect avail = screen->availableGeometry();
        resize(static_cast<int>(avail.width() * 0.9), static_cast<int>(avail.height() * 0.9));
    } else {
        resize(1280, 720);
    }
    setMinimumSize(640, 360);

    ThemeLoader::applyDarkTheme();

    auto* central = new QWidget();
    central->setObjectName("centralWidget");
    central->setFixedSize(1440, 810);

    auto* rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(10, 8, 10, 8);
    rootLayout->setSpacing(6);

    // --- Center Workspace (Left: Mixer + Pads/Aux | Right: LCD + Registration Memory) ---
    auto* centerArea = new QFrame(central);
    centerArea->setObjectName("centerArea");
    centerArea->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    auto* centerLayout = new QHBoxLayout(centerArea);
    centerLayout->setContentsMargins(10, 8, 10, 8);
    centerLayout->setSpacing(10);

    auto* leftWorkspace = new QWidget(centerArea);
    leftWorkspace->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    auto* leftGrid = new QHBoxLayout(leftWorkspace);
    leftGrid->setContentsMargins(0, 0, 0, 0);
    leftGrid->setSpacing(10);

    auto* mixerPanel = new MixerPanel(leftWorkspace);
    mixerPanel_ = mixerPanel;
    auto* padsAuxPanel = new PadsAuxPanel(leftWorkspace);
    padsAuxPanel_ = padsAuxPanel;
    leftGrid->addWidget(mixerPanel, 5);
    leftGrid->addWidget(padsAuxPanel, 4);

    auto* rightColumn = new QWidget(centerArea);
    rightColumn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    auto* rightColLayout = new QVBoxLayout(rightColumn);
    rightColLayout->setContentsMargins(0, 0, 0, 0);
    rightColLayout->setSpacing(8);

    lcdPanel_ = new LcdPanel(audio_.isBackendAvailable(), audio_.isInitialized(), rightColumn);
    GraphicsComboHelper::installOnAllCombos(lcdPanel_);
    connect(mixerPanel, &MixerPanel::midiPlayerRequested, lcdPanel_, &LcdPanel::showMidiPlayer);
    connect(lcdPanel_, &LcdPanel::operationModeClicked, this, [this]() {
        const auto current = midiOutput_ ? midiOutput_->operationMode() : midi::OperationMode::LiveShow;
        OperationModeDialog dlg(current, this);
        if (dlg.exec() == QDialog::Accepted) {
            setOperationMode(dlg.selectedMode());
        }
    });

    if (lcdPanel_->menuView()) {
        connect(lcdPanel_->menuView(), &ui::MenuView::simulationToggled, this,
                [this](bool enabled) { setSimulateNoKorg(enabled); });
    }
    connect(lcdPanel_, &LcdPanel::deviceVerificationClicked, this, [this]() {
        const auto st = (midiOutput_ && midiOutput_->isOpen())
            ? midi::DeviceVerificationState::PortOpenUnverified
            : midi::DeviceVerificationState::Disconnected;
        const QString port = midiOutput_ ? midiOutput_->currentPortName() : QString();
        DeviceVerificationDialog dlg(st, port, this);
        dlg.exec();
    });
    auto* regBar = new RegistrationBar(lcdPanel_, rightColumn);
    regBar_ = regBar;
    rightColLayout->addWidget(lcdPanel_, 1);
    rightColLayout->addWidget(regBar, 0);

    centerLayout->addWidget(leftWorkspace, 1);
    centerLayout->addWidget(rightColumn, 1);

    // --- Bottom Rhythm / Style Strip ---
    rhythmStrip_ = new RhythmStrip(central);
    rhythmStrip_->setStyleLoaded(false);
    if (lcdPanel_) lcdPanel_->setBpmValue(0);

    korgStylePlayer_ = std::make_shared<core::KorgMidiStylePlayer>(
        [this](int ch, std::uint8_t status, std::uint8_t d1, std::uint8_t d2, midi::MappingTrustStatus) {
            if (simulateNoKorg_) {
                // Modo Simulacao: NAO envia; somente registra o que sairia.
                const QString line = QStringLiteral("SIM ch=%1 %2 d1=%3 d2=%4")
                                         .arg(ch)
                                         .arg(status, 2, 16, QLatin1Char('0'))
                                         .arg(d1)
                                         .arg(d2);
                simulationLog_.append(line);
                if (simulationLog_.size() > 4000) simulationLog_.removeFirst();
                qWarning().noquote() << line;
                return;
            }
            if (!midiOutput_) return;
            if (status == 0x90) midiOutput_->sendNoteOn(ch, d1, d2);
            else if (status == 0x80) midiOutput_->sendNoteOff(ch, d1);
            else if (status == 0xB0) midiOutput_->sendControlChange(ch, d1, d2);
            else if (status == 0xC0) midiOutput_->sendProgramChange(ch, d1);
        },
        [this]() {
            if (korgRouter_) korgRouter_->panicActiveChannels();
        });

    connect(rhythmStrip_, &RhythmStrip::playToggled, this, [this](bool playing) {
        if (!playing) {
            korgStylePlayer_->stop();
            // Para o pisca: sem virada, o pendente nao pode ficar preso.
            if (rhythmStrip_) rhythmStrip_->setPendingElement(-1);
            korgPendingElement_ = -1;
            korgPendingTicks_ = 0;
            return;
        }
        const bool korgConnected = (midiOutput_ && midiOutput_->isOpen());
        const bool liveShow =
            (midiOutput_ && midiOutput_->operationMode() == midi::OperationMode::LiveShow);
        const auto decision = core::decideStyleStart(simulateNoKorg_, liveShow, korgConnected);
        if (decision == core::StyleStartDecision::BlockNoKorg) {
            // Sem Korg e sem simulacao: nao inicia. Desmarca o START/STOP (senao
            // o botao fica "ligado" sem tocar) e NAO escreve sobre o nome do ritmo.
            qWarning() << "[START] Korg desconectado - START bloqueado";
            if (korgStylePlayer_) korgStylePlayer_->cancelFade();
            if (auto* b = (rhythmStrip_ ? rhythmStrip_->startStopButton() : nullptr)) {
                b->blockSignals(true);
                b->setChecked(false);
                b->blockSignals(false);
            }
            return;
        }
        if (decision == core::StyleStartDecision::Simulate) {
            clearSimulationLog();
            qWarning() << "[SIM] START (Modo Simulacao) - sem Korg; apenas log";
        }
        korgStylePlayer_->start();
    });
    connect(rhythmStrip_, &RhythmStrip::variationSelected, this, [this](int idx, bool) {
        korgStylePlayer_->requestElement(static_cast<core::KorgStyleElementId>(std::clamp(idx, 0, 3)));
    });

    // P2.3: clique de secao (modo Korg). Parado = troca IMEDIATA; tocando = agenda
    // na virada. MAIN A..D com AUTO FILL ON toca o FILL correspondente e entra no MAIN.
    connect(rhythmStrip_, &RhythmStrip::elementSelected, this, [this](int id) {
        static const int kFillForMain[4] = {6, 7, 13, 14}; // A->Fill1 B->Fill2 C->Fill3 D->Fill4
        const bool playing = korgStylePlayer_ && korgStylePlayer_->isPlaying();
        const bool autoFillOn = rhythmStrip_ && rhythmStrip_->autoFillEnabled();
        const bool isMain = (id >= 0 && id <= 3);

        if (!playing) {
            // Parado: MAIN A..D troca na hora. One-shot (INTRO/FILL/BREAK/ENDING)
            // fica ARMADO: o START comeca por ele (INTRO/FILL/BREAK voltam ao MAIN;
            // ENDING toca e para). Como no arranjador KORG.
            if (korgStylePlayer_) {
                korgStylePlayer_->setActiveElementImmediate(static_cast<core::KorgStyleElementId>(id));
            }
            if (rhythmStrip_) {
                rhythmStrip_->setActiveElement(id);
                rhythmStrip_->setPendingElement(-1);
            }
            lastAppliedKorgElement_ = id;
            korgPendingElement_ = -1;
            korgPendingTicks_ = 0;
        } else if (isMain && autoFillOn) {
            // Tocando + AUTO FILL ON: base = MAIN, agenda o FILL (toca e volta ao MAIN).
            const int fillId = kFillForMain[id];
            if (korgStylePlayer_) {
                korgStylePlayer_->setActiveElement(static_cast<core::KorgStyleElementId>(id));
                korgStylePlayer_->setActiveElement(static_cast<core::KorgStyleElementId>(fillId));
            }
            if (rhythmStrip_) rhythmStrip_->setPendingElement(id); // pisca no MAIN clicado
            korgPendingElement_ = id;
            korgPendingTicks_ = 0;
        } else {
            // Tocando: agenda a secao (MAIN com AUTO FILL OFF, ou FILL/INTRO/END/BREAK).
            const int activeNow = static_cast<int>(korgStylePlayer_->activeElement());
            if (korgStylePlayer_) {
                korgStylePlayer_->setActiveElement(static_cast<core::KorgStyleElementId>(id));
            }
            if (rhythmStrip_ && !(isMain && id == activeNow)) {
                rhythmStrip_->setPendingElement(id);
                korgPendingElement_ = id;
                korgPendingTicks_ = 0;
            } else {
                korgPendingElement_ = -1;
                korgPendingTicks_ = 0;
            }
        }
        if (simulateNoKorg_) {
            const QString line =
                QStringLiteral("SIM SECT pedido=%1 -> %2")
                    .arg(korgElementName(id))
                    .arg(playing ? QStringLiteral("aguarda virada")
                                 : (isMain ? QStringLiteral("imediato")
                                           : QStringLiteral("armado (START toca)")));
            simulationLog_.append(line);
            if (simulationLog_.size() > 4000) simulationLog_.removeFirst();
            qWarning().noquote() << line;
        }
    });
    // Sincroniza ACESO/PISCA com o que o player aplicou (50-100 ms).
    sectionSyncTimer_ = new QTimer(this);
    sectionSyncTimer_->setInterval(80);
    connect(sectionSyncTimer_, &QTimer::timeout, this, &MainWindow::syncKorgSectionState);
    sectionSyncTimer_->start();

    rootLayout->addWidget(centerArea, 1);
    rootLayout->addWidget(rhythmStrip_, 0);

    scene_ = new QGraphicsScene(this);
    scene_->setStickyFocus(true);
    if (auto* proxy = scene_->addWidget(central)) {
        proxy->setFocusPolicy(Qt::StrongFocus);
    }

    view_ = new QGraphicsView(scene_, this);
    view_->setInteractive(true);
    view_->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
    view_->setViewportUpdateMode(QGraphicsView::FullViewportUpdate);
    view_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view_->setFrameShape(QFrame::NoFrame);
    view_->setObjectName("mainGraphicsView");
    setCentralWidget(view_);

    auto* reloadThemeShortcut = new QShortcut(QKeySequence(Qt::Key_F5), this);
    reloadThemeShortcut->setContext(Qt::ApplicationShortcut);
    connect(reloadThemeShortcut, &QShortcut::activated, this, [this]() {
        QString err;
        if (ThemeLoader::applyDarkTheme(nullptr, &err)) {
            if (lcdPanel_) {
                lcdPanel_->setStyleStateText("Tema QSS recarregado (F5)");
            }
        } else if (lcdPanel_) {
            lcdPanel_->setStyleStateText(err);
        }
    });

    // --- Orchestrator Connections (UI Modules <-> ArrangerCore) ---
    connect(padsAuxPanel, &PadsAuxPanel::padTriggered, this, [this](int padIdx, const QString& padName) {
        lcdPanel_->setStyleStateText(QString("PAD %1: %2").arg(padIdx + 1).arg(padName));
    });
    connect(padsAuxPanel, &PadsAuxPanel::bpmChanged, this, [this](int bpm) {
        lcdPanel_->setBpmValue(bpm);
        core_.setBpm(static_cast<double>(bpm));
        if (korgStylePlayer_) korgStylePlayer_->setBpm(bpm > 0 ? bpm : 120);
    });
    connect(padsAuxPanel, &PadsAuxPanel::balanceChanged, this, [this](int val) {
        // BALANCE (KORG Pa): <0 prioriza STYLE (atenua KBD); >0 prioriza KBD (atenua STYLE); 0 = centro.
        int styleGain = 1000;
        int kbdGain = 1000;
        if (val > 0) {
            styleGain = 1000 * (64 - std::clamp(val, 0, 64)) / 64;
        } else if (val < 0) {
            kbdGain = 1000 * (64 + std::clamp(val, -64, 0)) / 64;
        }
        if (korgStylePlayer_) korgStylePlayer_->setStyleBalanceGainPermille(styleGain);
        if (korgRouter_) korgRouter_->setKeyboardBalanceGainPermille(kbdGain);
        qWarning() << "[BALANCE]" << val << "styleGain" << styleGain << "kbdGain" << kbdGain;
    });
    connect(padsAuxPanel, &PadsAuxPanel::masterVolumeChanged, this, [this](int val) {
        // MASTER (KORG Pa): volume geral de tudo que o sistema envia (estilo + vozes).
        const int permille = (std::clamp(val, 0, 127) * 1000 + 63) / 127;
        if (korgStylePlayer_) korgStylePlayer_->setMasterGainPermille(permille);
        if (korgRouter_) korgRouter_->setMasterGainPermille(permille);
        qWarning() << "[MASTER]" << val << "(" << permille << "permille)";
    });

    // Fase 11 - VALUE contextual: alvo selecionado por clique (labels) ou fader do MIXER.
    connect(mixerPanel, &MixerPanel::midiChannelFocused, this, [this](int ch) {
        if (padsAuxPanel_) {
            padsAuxPanel_->setValueTarget(PadsAuxPanel::ValueTarget::MixerChannel, ch);
            padsAuxPanel_->setValueDialValue(mixerPanel_->midiChannelVolume(ch));
            qWarning() << "[VALUE] foco no canal" << (ch + 1) << "(MIXER)";
        }
    });
    connect(padsAuxPanel, &PadsAuxPanel::valueTargetChanged, this,
            [this](PadsAuxPanel::ValueTarget target, int ch) {
                if (target == PadsAuxPanel::ValueTarget::MixerChannel && padsAuxPanel_ && mixerPanel_) {
                    padsAuxPanel_->setValueDialValue(mixerPanel_->midiChannelVolume(ch));
                }
                if (lcdPanel_) {
                    lcdPanel_->setBpmFieldFocused(target == PadsAuxPanel::ValueTarget::Bpm);
                }
                qWarning() << "[VALUE] alvo:"
                           << (padsAuxPanel_ ? padsAuxPanel_->valueTargetName() : QString());
            });
    if (lcdPanel_) {
        connect(lcdPanel_, &LcdPanel::bpmFieldClicked, this, [this]() {
            if (padsAuxPanel_) padsAuxPanel_->setValueTarget(PadsAuxPanel::ValueTarget::Bpm);
        });
    }
    connect(padsAuxPanel, &PadsAuxPanel::mixerValueChanged, this, [this](int ch, int val) {
        if (mixerPanel_) mixerPanel_->nudgeMidiChannelVolume(ch, val);
    });
    connect(mixerPanel, &MixerPanel::midiChannelVolumeChanged, this, [this](int ch, int vol) {
        if (padsAuxPanel_ &&
            padsAuxPanel_->valueTarget() == PadsAuxPanel::ValueTarget::MixerChannel &&
            padsAuxPanel_->valueTargetMixerChannel() == ch) {
            padsAuxPanel_->setValueDialValue(vol);
        }
    });
    connect(lcdPanel_, &LcdPanel::bpmChanged, this, [this, padsAuxPanel](int bpm) {
        padsAuxPanel->setBpmValue(bpm);
        core_.setBpm(static_cast<double>(bpm));
        if (korgStylePlayer_) korgStylePlayer_->setBpm(bpm > 0 ? bpm : 120);
    });
    connect(padsAuxPanel, &PadsAuxPanel::bassInversionToggled, this, [this](bool enabled) {
        if (korgStylePlayer_) korgStylePlayer_->setBassInversion(enabled);
        qWarning() << "[BASS INVERSION]" << (enabled ? "ON" : "OFF");
    });
    connect(padsAuxPanel, &PadsAuxPanel::manualBassToggled, this, [this](bool enabled) {
        if (korgStylePlayer_) korgStylePlayer_->setManualBassEnabled(enabled);
        qWarning() << "[MANUAL BASS]" << (enabled ? "ON" : "OFF");
    });

    connect(padsAuxPanel, &PadsAuxPanel::stsSelected, this, [this](int idx) {
        sendKorgControlProgram(64 + idx, QStringLiteral("STS %1").arg(idx + 1));
    });
    connect(padsAuxPanel, &PadsAuxPanel::tempoLockToggled, this, [this](bool enabled) {
        tempoLocked_ = enabled;
        qWarning() << "[TEMPO LOCK]" << (enabled ? "ON" : "OFF");
    });
    connect(padsAuxPanel, &PadsAuxPanel::styleChangeRequested, this, [this]() {
        if (previousStylePath_.isEmpty()) {
            qWarning() << "[STYLE CHANGE] sem estilo anterior";
            return;
        }
        const QString target = previousStylePath_;
        const int idx = previousStyleIndex_;
        if (!loadKorgStyleFile(target, idx)) {
            qWarning() << "[STYLE CHANGE] falha ao carregar" << target;
        } else {
            qWarning() << "[STYLE CHANGE] ->" << target;
        }
    });
    connect(padsAuxPanel, &PadsAuxPanel::snapshotToggled, this, [this](bool on) {
        if (on) {
            memorySnapshot_ = captureKorgSnapshot();
            qWarning() << "[SNAPSHOT] guardado (BPM" << memorySnapshot_.bpm << "var"
                       << memorySnapshot_.variation << ")";
        } else if (memorySnapshot_.valid) {
            applyKorgSnapshot(memorySnapshot_, false);
            qWarning() << "[SNAPSHOT] restaurado";
        }
    });

    // --- Registration Memory (RegistrationBar): MEMORY arma gravacao; slot 1..10 grava/recall ---
    if (regBar_) {
        connect(regBar_, &RegistrationBar::memoryToggled, this, [this](bool armed) {
            registrationArmed_ = armed;
            qWarning() << "[REG] MEMORY"
                       << (armed ? "armado (clique 1..10 para gravar)" : "off (1..10 restaura)");
        });
        connect(regBar_, &RegistrationBar::freezeToggled, this, [this](bool frozen) {
            registrationFreeze_ = frozen;
            qWarning() << "[REG] FREEZE" << (frozen ? "ON (recall mantem BPM/mixer)" : "off");
        });
        connect(regBar_, &RegistrationBar::slotTriggered, this, [this](int slot) {
            handleRegistrationSlot(slot);
        });
        connect(regBar_, &RegistrationBar::bankChanged, this, [this](int bank) {
            currentRegBank_ = bank;
            qWarning() << "[REG] banco" << (bank + 1);
        });
        connect(regBar_, &RegistrationBar::saveRequested, this, [this]() {
            saveRegistrations();
            qWarning() << "[REG] salvo em registrations.json";
        });
        loadRegistrations();
        regBar_->setCurrentBank(currentRegBank_);
    }
    connect(padsAuxPanel, &PadsAuxPanel::transposeChanged, lcdPanel_, &LcdPanel::setTransposeText);
    connect(lcdPanel_, &LcdPanel::testToneToggled, this, [this](bool checked) {
        core_.setTestToneEnabled(checked);
    });

    connect(rhythmStrip_, &RhythmStrip::variationSelected, this, [this](int idx, bool autoFill) {
        core_.setVariation(idx);
        if (autoFill) {
            core_.triggerFill();
        }
    });
    connect(rhythmStrip_, &RhythmStrip::fillTriggered, this, [this](int) {
        core_.triggerFill();
    });
    connect(rhythmStrip_, &RhythmStrip::playToggled, this, [this](bool playing) {
        if (playing) {
            core_.play();
        } else {
            core_.stop();
        }
    });
    connect(rhythmStrip_, &RhythmStrip::accompToggled, this, [this](bool enabled) {
        if (korgStylePlayer_) {
            korgStylePlayer_->setAccompEnabled(enabled);
        }
        qWarning() << "[ACCOMP]" << (enabled ? "ON" : "OFF (so Drums)");
    });
    connect(rhythmStrip_, &RhythmStrip::syncStartToggled, this, [this](bool enabled) {
        syncStartArmed_ = enabled;
        qWarning() << "[SYNC START]" << (enabled ? "armado (toca na 1a tecla/acorde)" : "off");
    });
    connect(rhythmStrip_, &RhythmStrip::syncStopToggled, this, [this](bool enabled) {
        syncStopEnabled_ = enabled;
        qWarning() << "[SYNC STOP]" << (enabled ? "armado" : "off");
    });
    connect(rhythmStrip_, &RhythmStrip::fadeRequested, this, [this]() {
        if (!korgStylePlayer_) return;
        if (korgStylePlayer_->isPlaying()) {
            korgStylePlayer_->startFadeOut(600);
            qWarning() << "[FADE] OUT";
        } else {
            korgStylePlayer_->armFadeIn(600);
            if (auto* sb = rhythmStrip_ ? rhythmStrip_->startStopButton() : nullptr) {
                if (!sb->isChecked()) sb->setChecked(true); // gate/start (se bloqueado, cancelFade)
            }
            qWarning() << "[FADE] IN";
        }
    });
    connect(rhythmStrip_, &RhythmStrip::tapResetRequested, this, [this]() {
        if (korgStylePlayer_ && korgStylePlayer_->isPlaying()) {
            korgStylePlayer_->resetToBarStart();
            qWarning() << "[TAP] RESET compasso 1";
            return;
        }
        const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
        if (tapCount_ > 0 && (nowMs - lastTapMs_) > 2500) {
            tapCount_ = 0;
            tapAccumMs_ = 0;
        }
        if (tapCount_ > 0) tapAccumMs_ += (nowMs - lastTapMs_);
        lastTapMs_ = nowMs;
        ++tapCount_;
        if (tapCount_ >= 2) {
            const double avgMs = static_cast<double>(tapAccumMs_) / static_cast<double>(tapCount_ - 1);
            int bpm = static_cast<int>(60000.0 / std::max(1.0, avgMs) + 0.5);
            bpm = std::clamp(bpm, 32, 300);
            if (lcdPanel_) {
                lcdPanel_->setBpmValue(bpm);
                emit lcdPanel_->bpmChanged(bpm); // handler existente atualiza pads + core + player
            }
            qWarning() << "[TAP] bpm=" << bpm;
        }
    });

    // --- MIDI Input (RtMidi) <-> ArrangerCore <-> LcdPanel ---
    midiInput_ = new midi::MidiInputManager(this);
    midiOutput_ = new midi::MidiOutputManager(this);
    korgRouter_ = new midi::KorgMidiRouter(core_, midiOutput_, this);
    if (const QString appDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation); !appDir.isEmpty()) {
        QDir().mkpath(appDir);
        korgRouter_->setPersistencePath((appDir + "/korg_sysex.json").toStdString());
        korgRouter_->loadMappings();
    }
    // Estado inicial do Modo Simulacao: em LiveShow fica TRAVADO (disabled) e OFF.
    if (lcdPanel_ && lcdPanel_->menuView() && midiOutput_) {
        const bool liveShow = (midiOutput_->operationMode() == midi::OperationMode::LiveShow);
        lcdPanel_->menuView()->setSimulationLocked(liveShow);
        lcdPanel_->menuView()->setSimulationEnabled(false);
        lcdPanel_->setSimulationBadge(false);
    }
    if (auto* audioView = lcdPanel_->audioView()) {
        audioView->setMidiPorts(midiInput_->availablePorts());
        audioView->setMidiOutPorts(midiOutput_->availablePorts());
        connect(audioView, &AudioView::refreshMidiPortsRequested, this, [this, audioView]() {
            audioView->setMidiPorts(midiInput_->availablePorts());
        });
        connect(audioView, &AudioView::connectMidiPortRequested, this, [this](unsigned int idx) {
            midiInput_->openPort(idx);
        });
        connect(audioView, &AudioView::disconnectMidiRequested, this, [this]() {
            midiInput_->close();
        });
        connect(midiInput_, &midi::MidiInputManager::connectionChanged, this, [this, audioView](bool connected, const QString& name) {
            audioView->setMidiConnectionState(connected, name);
            if (!connected) {
                core_.clearMidiNotes();
                lcdPanel_->setChordText("---");
            }
        });
        connect(midiInput_, &midi::MidiInputManager::errorOccurred, audioView, &AudioView::setMidiError);

        connect(audioView, &AudioView::refreshMidiOutPortsRequested, this, [this, audioView]() {
            audioView->setMidiOutPorts(midiOutput_->availablePorts());
        });
        connect(audioView, &AudioView::connectMidiOutPortRequested, this, [this](unsigned int idx) {
            midiOutput_->openPort(idx);
        });
        connect(audioView, &AudioView::disconnectMidiOutRequested, this, [this]() {
            midiOutput_->close();
        });
        connect(midiOutput_, &midi::MidiOutputManager::connectionChanged, audioView, &AudioView::setMidiOutConnectionState);
        connect(midiOutput_, &midi::MidiOutputManager::errorOccurred, audioView, &AudioView::setMidiOutError);
        connect(audioView, &AudioView::outputTargetSelected, this, [this, audioView](int idx) {
            if (korgRouter_) {
                if (idx == 0 && korgRouter_->outputTarget() == midi::OutputTarget::ExternalKorgMidi) {
                    korgRouter_->panicActiveChannels();
                }
                korgRouter_->setOutputTarget(idx == 1 ? midi::OutputTarget::ExternalKorgMidi : midi::OutputTarget::InternalSF2);
            }
            audioView->setOutputTargetState(idx);
            if (auto* mpv = lcdPanel_->midiPlayerView()) {
                mpv->setOutputTargetState(idx);
            }
        });
        auto syncSysExMappings = [this, audioView]() {
            if (!korgRouter_) return;
            QVector<QPair<QString, QString>> list;
            for (const auto& m : korgRouter_->mappings()) {
                list.append({QString::fromStdString(m.actionId), QString::fromStdString(m.hexPattern)});
            }
            audioView->setSysExMappings(list);
        };
        syncSysExMappings();
        connect(audioView, &AudioView::sysExLearned, this, [this, syncSysExMappings](const QString& actionId, const QString& hexPattern) {
            if (korgRouter_) {
                korgRouter_->setMapping(actionId.toStdString(), hexPattern.toStdString());
                syncSysExMappings();
            }
        });
        connect(audioView, &AudioView::sysExMappingDeleteRequested, this, [this, syncSysExMappings](const QString& actionId) {
            if (korgRouter_) {
                korgRouter_->removeMapping(actionId.toStdString());
                syncSysExMappings();
            }
        });
        connect(midiInput_, &midi::MidiInputManager::controlChangeReceived, this, [this, audioView](int ch, int cc, int val) {
            audioView->appendMidiMonitor(QString("CC ch=%1 cc=%2 val=%3").arg(ch + 1).arg(cc).arg(val), false);
            if (korgRouter_) korgRouter_->handleIncomingControlChange(cc, val);
        });
        connect(midiInput_, &midi::MidiInputManager::programChangeReceived, this, [this, audioView](int ch, int prog) {
            audioView->appendMidiMonitor(QString("PC ch=%1 prog=%2").arg(ch + 1).arg(prog), false);
            if (korgRouter_) korgRouter_->handleIncomingProgramChange(prog);
        });
        connect(midiInput_, &midi::MidiInputManager::pitchBendReceived, this, [this, audioView](int ch, int val) {
            audioView->appendMidiMonitor(QString("PB ch=%1 val=%2").arg(ch + 1).arg(val), false);
            if (korgRouter_) korgRouter_->handleIncomingPitchBend(val);
        });
        connect(midiInput_, &midi::MidiInputManager::sysExReceived, this, [this, audioView](const QByteArray& data) {
            const QString hex = QString::fromStdString(midi::KorgMidiRouter::toHexString(data));
            audioView->appendMidiMonitor(hex, true);
            if (korgRouter_) {
                const std::string action = korgRouter_->matchSysEx(data);
                if (action == "Start/Stop") {
                    if (core_.sharedState().isPlaying.load(std::memory_order_relaxed)) {
                        core_.stop();
                    } else {
                        core_.play();
                    }
                } else if (action == "Main A") {
                    core_.setVariation(0);
                } else if (action == "Main B") {
                    core_.setVariation(1);
                } else if (action == "Main C") {
                    core_.setVariation(2);
                } else if (action == "Main D") {
                    core_.setVariation(3);
                } else if (action == "Fill 1") {
                    core_.triggerFill();
                }
            }
        });

        auto populateAudioDevices = [this, audioView](audio::AudioBackend backend) {
            const auto devs = audio_.enumerateDevices(backend);
            QStringList names;
            for (const auto& d : devs) {
                names.append(QString::fromStdString(d.name));
            }
            audioView->setAudioDevices(names);
            if (!audio_.isBackendSupported(backend)) {
                audioView->setAudioStatus(audio::AudioStatus::Unavailable,
                    "ASIO requer SDK proprietario da Steinberg", audio_.estimatedLatencyMs());
            } else {
                audioView->setAudioStatus(audio_.status(),
                    QString::fromStdString(audio_.lastError()), audio_.estimatedLatencyMs());
            }
        };
        populateAudioDevices(audio::AudioBackend::Wasapi);
        connect(audioView, &AudioView::audioBackendSelected, this, populateAudioDevices);
        connect(audioView, &AudioView::refreshAudioDevicesRequested, this, populateAudioDevices);
        connect(audioView, &AudioView::applyAudioConfigRequested, this, [this, audioView](const audio::AudioConfig& cfg) {
            audio_.reconfigure(cfg);
            audioView->setAudioStatus(audio_.status(),
                QString::fromStdString(audio_.lastError()), audio_.estimatedLatencyMs());
        });
        audioView->setSf2BackendState(
            0,
            core::SoundLibraryController::isFluidSynthAvailable());
        connect(audioView, &AudioView::sf2BackendSelected, this, [this, audioView](int idx) {
            if (!libraryController_) return;
            const auto backend = (idx == 1) ? audio::Sf2Backend::FluidSynth : audio::Sf2Backend::TinySoundFont;
            audioView->setAudioStatus(audio::AudioStatus::Ready, "Carregando motor SF2...", audio_.estimatedLatencyMs());
            auto* switchThread = QThread::create([this, backend]() {
                libraryController_->setPreferredSf2Backend(backend);
            });
            connect(switchThread, &QThread::finished, this, [this, audioView, switchThread]() {
                audioView->setAudioStatus(audio_.status(),
                    QString::fromStdString(audio_.lastError()), audio_.estimatedLatencyMs());
                switchThread->deleteLater();
            });
            switchThread->start();
        });
    }

    connect(midiInput_, &midi::MidiInputManager::noteOnReceived, this, [this](std::uint8_t ch, std::uint8_t note, std::uint8_t vel) {
        // SYNC STOP: registra teclas seguradas.
        kbdNotesHeld_[note & 0x7F] = (vel > 0);
        // Acorde do teclado -> CV por ChordTable + transposicao NTT no motor Korg.
        korgChordRecognizer_.noteOn(note, vel);
        const core::ChordResult kch = korgChordRecognizer_.recognize();
        if (korgStylePlayer_) {
            korgStylePlayer_->setChord(kch.root, kch.quality, kch.bass, kch.valid);
        }
        // SYNC START: armado e parado -> a 1a tecla/acorde inicia (respeita o gate).
        if (vel > 0 && syncStartArmed_ && korgStyleLoaded_ && korgStylePlayer_ &&
            !korgStylePlayer_->isPlaying() && rhythmStrip_) {
            if (auto* sb = rhythmStrip_->startStopButton()) {
                if (sb->isEnabled() && !sb->isChecked()) sb->setChecked(true);
            }
        }
        if (korgRouter_ && korgRouter_->outputTarget() == midi::OutputTarget::ExternalKorgMidi) {
            korgRouter_->handleIncomingNoteOn(note, vel);
            lcdPanel_->setChordText(QString::fromStdString(kch.name));
            return;
        }
        core_.handleMidiNoteOn(note, vel);
        lcdPanel_->setChordText(QString::fromStdString(kch.name));
        if (libraryController_) {
            libraryController_->noteOn(static_cast<int>(ch), note, static_cast<float>(vel) / 127.0f);
        }
    });
    connect(midiInput_, &midi::MidiInputManager::noteOffReceived, this, [this](std::uint8_t ch, std::uint8_t note) {
        kbdNotesHeld_[note & 0x7F] = false;
        if (syncStopEnabled_ && korgStylePlayer_ && korgStylePlayer_->isPlaying()) {
            bool anyHeld = false;
            for (bool held : kbdNotesHeld_) {
                if (held) {
                    anyHeld = true;
                    break;
                }
            }
            if (!anyHeld) {
                qWarning() << "[SYNC STOP] ultima tecla solta - parando";
                if (auto* sb = rhythmStrip_ ? rhythmStrip_->startStopButton() : nullptr) {
                    if (sb->isChecked()) sb->setChecked(false); // playToggled(false) -> stop
                } else {
                    korgStylePlayer_->stop();
                }
            }
        }
        korgChordRecognizer_.noteOff(note);
        const core::ChordResult kch = korgChordRecognizer_.recognize();
        if (korgStylePlayer_) {
            korgStylePlayer_->setChord(kch.root, kch.quality, kch.bass, kch.valid);
        }
        if (korgRouter_ && korgRouter_->outputTarget() == midi::OutputTarget::ExternalKorgMidi) {
            korgRouter_->handleIncomingNoteOff(note);
            lcdPanel_->setChordText(QString::fromStdString(kch.name));
            return;
        }
        core_.handleMidiNoteOff(note);
        lcdPanel_->setChordText(QString::fromStdString(kch.name));
        if (libraryController_) {
            libraryController_->noteOff(static_cast<int>(ch), note);
        }
    });

    connect(mixerPanel, &MixerPanel::voiceVolumeChanged, this, [this](int layer, int vol) {
        if (korgRouter_) korgRouter_->setVoiceVolume(layer, vol);
    });
    connect(mixerPanel, &MixerPanel::voiceMuteToggled, this, [this](int layer, bool muted) {
        if (korgRouter_) korgRouter_->setVoiceMute(layer, muted);
    });
    connect(mixerPanel, &MixerPanel::voiceSoloToggled, this, [this](int layer, bool soloed) {
        if (korgRouter_) korgRouter_->setVoiceSolo(layer, soloed);
    });

    // --- Pack Instalacao <-> SoundLibraryController <-> Sound Browser ---
    libraryController_ = std::make_unique<core::SoundLibraryController>(&audio_, 48000);
    {
        const QString rel = QStringLiteral("assets/catalogs/korg_pa_factory.json");
        const QString appDir = QCoreApplication::applicationDirPath();
        const QStringList candidates = {
            QDir::current().filePath(rel),
            QDir(appDir).filePath(QStringLiteral("../../") + rel),
            QDir(appDir).filePath(QStringLiteral("../") + rel),
            QDir(appDir).filePath(rel),
        };
        for (const QString& path : candidates) {
            const QString clean = QDir::cleanPath(path);
            if (QFileInfo::exists(clean)) {
                libraryController_->loadHardwareCatalogJson(clean.toStdString());
                break;
            }
        }
    }

    auto openChannelPresetPicker = [this, mixerPanel](int midiChannel0To15, bool isVoiceLayer) {
        if (!libraryController_) return;
        const auto packs = libraryController_->listLoadedPacks();
        const bool isKorgMode = korgRouter_ && (korgRouter_->outputTarget() == midi::OutputTarget::ExternalKorgMidi);
        if (packs.empty() && libraryController_->listHardwarePresets().empty()) return;

        PresetPickerDialog dlg(
            *libraryController_,
            packs,
            this,
            isKorgMode ? PresetPickerDialog::SourceFilter::KorgOnly : PresetPickerDialog::SourceFilter::All,
            korgRouter_);

        connect(&dlg, &PresetPickerDialog::presetPreviewRequested, this, [this, midiChannel0To15](const core::SoundPatchEntry& patch) {
            if (korgRouter_ && korgRouter_->outputTarget() == midi::OutputTarget::ExternalKorgMidi && patch.isHardwareKorg) {
                korgRouter_->sendBankAndProgram(
                    midiChannel0To15,
                    patch.address.msb,
                    patch.address.lsb,
                    patch.address.program);
            }
        });

        if (dlg.exec() == QDialog::Accepted) {
            if (const auto chosen = dlg.selectedPatch()) {
                if (korgRouter_ && korgRouter_->outputTarget() == midi::OutputTarget::ExternalKorgMidi && chosen->isHardwareKorg) {
                    if (isVoiceLayer) {
                        korgRouter_->sendBankAndProgram(
                            midiChannel0To15,
                            chosen->address.msb,
                            chosen->address.lsb,
                            chosen->address.program);
                    } else {
                        korgRouter_->setChannelKorgPresetOverride(
                            midiChannel0To15,
                            chosen->address.msb,
                            chosen->address.lsb,
                            chosen->address.program);
                    }
                } else {
                    libraryController_->selectPatchOnChannel(midiChannel0To15, chosen->address);
                }
                const QString name = QString::fromStdString(chosen->name);
                if (isVoiceLayer && midiChannel0To15 >= 0 && midiChannel0To15 < 4) {
                    VoiceIdentity& vi = voiceIdentity_[static_cast<std::size_t>(midiChannel0To15)];
                    vi.valid = true;
                    vi.name = name;
                    vi.msb = chosen->address.msb;
                    vi.lsb = chosen->address.lsb;
                    vi.program = chosen->address.program;
                    vi.kind = (korgRouter_ && korgRouter_->outputTarget() == midi::OutputTarget::ExternalKorgMidi && chosen->isHardwareKorg) ? 1 : 2;
                    mixerPanel->setVoiceInstrument(midiChannel0To15, name);
                    if (auto* kbd = lcdPanel_->kbdSetView()) {
                        kbd->setSoundPartName(midiChannel0To15, name);
                    }
                } else if (!isVoiceLayer && midiChannel0To15 >= 0 && midiChannel0To15 < 16) {
                    mixerPanel->setMidiChannelInstrument(midiChannel0To15, name);
                }
            }
        }
    };

    auto activeBrowserChannel = std::make_shared<int>(0);
    auto activeBrowserIsVoice = std::make_shared<bool>(true);

    if (auto* kbd = lcdPanel_->kbdSetView()) {
        connect(kbd, &KbdSetView::soundPartClicked, this, [this, activeBrowserChannel, activeBrowserIsVoice, openChannelPresetPicker](int partIdx) {
            *activeBrowserChannel = partIdx;
            *activeBrowserIsVoice = true;
            if (auto* stb = lcdPanel_->styleBrowser()) {
        auto refreshStyleBrowser = [this, stb](int catIdx, int bankIdx = -1) {
            const int userIdx = std::clamp(catIdx, 0, 9);
            const int slotIdx = std::clamp(bankIdx >= 0 ? bankIdx : stb->currentBankIndex(), 0, 15);
            stb->setBankNames(core::SetStyleImporter::loadCategoryNames(userIdx));
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(slotIdx + 1));
            QStringList names;
            if (dir.exists()) {
                const QStringList files = dir.entryList(
                    {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                    QDir::Files | QDir::Readable, QDir::Name);
                for (const QString& f : files) {
                    const QString fp = dir.filePath(f);
                    names.append(QStringLiteral("%1 [%2]")
                                     .arg(QFileInfo(f).completeBaseName(),
                                          QStringLiteral("Verified")));
                }
            }
            stb->setItems(names);
            if (names.isEmpty() && lcdPanel_) lcdPanel_->setBpmValue(0);

            // Vazios: desabilita slots (lateral 1..16) e abas (U1..U10) + visual.
            auto dirHasSty = [](const QDir& d) -> bool {
                if (!d.exists()) return false;
                return !d.entryList({QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                                    QDir::Files | QDir::Readable, QDir::Name)
                            .isEmpty();
            };
            const QDir styBase(QStringLiteral("%1/imports/styles").arg(QDir::currentPath()));
            for (int s = 0; s < 16; ++s) {
                const QDir sd(styBase.filePath(
                    QStringLiteral("user_%1/slot_%2").arg(userIdx + 1).arg(s + 1)));
                stb->setBankEnabled(s, dirHasSty(sd));
            }
            for (int u = 0; u < 10; ++u) {
                bool occupied = false;
                for (int s = 0; s < 16 && !occupied; ++s) {
                    const QDir sd(styBase.filePath(
                        QStringLiteral("user_%1/slot_%2").arg(u + 1).arg(s + 1)));
                    occupied = dirHasSty(sd);
                }
                stb->setCategoryEnabled(u, occupied);
            }
        };

        refreshStyleBrowser(0, 0);
        connect(stb, &BrowserView::categorySelected, this, [refreshStyleBrowser, stb](int catIdx) {
            refreshStyleBrowser(catIdx, stb->currentBankIndex());
        });
        connect(stb, &BrowserView::bankSelected, this, [refreshStyleBrowser, stb](int bankIdx) {
            refreshStyleBrowser(stb->currentCategoryIndex(), bankIdx);
        });
        connect(stb, &BrowserView::renameRequested, this, [this, refreshStyleBrowser, stb](int bankIdx, int) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const int slotIdx = std::clamp(bankIdx, 0, 15);
            const QStringList currentNames = core::SetStyleImporter::loadCategoryNames(userIdx);
            bool ok = false;
            const QString newName = QInputDialog::getText(
                this,
                QStringLiteral("Renomear Categoria"),
                QStringLiteral("Nome do Slot %1 em U%2:").arg(slotIdx + 1).arg(userIdx + 1),
                QLineEdit::Normal,
                currentNames.value(slotIdx),
                &ok);
            if (ok && core::SetStyleImporter::saveCategoryName(userIdx, slotIdx, newName)) {
                refreshStyleBrowser(userIdx, slotIdx);
            }
        });
        connect(stb, &BrowserView::itemSelected, this, [this, stb](int, int absSlot) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot >= 0 && absSlot < files.size()) {
                const QString fp = dir.filePath(files[absSlot]);
                const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(userIdx);
                const QString bankLabel = QStringLiteral("U%1 - %2").arg(userIdx + 1).arg(cats.value(std::clamp(stb->currentBankIndex(), 0, 15)));

                int internalIdx = 0;
                QFile mf(fp + QStringLiteral(".meta.json"));
                if (mf.open(QIODevice::ReadOnly)) {
                    internalIdx = QJsonDocument::fromJson(mf.readAll()).object().value(QStringLiteral("internalIndex")).toInt(0);
                }
                loadKorgStyleFile(fp, internalIdx);

                lcdPanel_->setStyleStateText(
                    baseName);
                if (auto* kbd = lcdPanel_->kbdSetView()) {
                    kbd->setBankAndMeterText(bankLabel, QStringLiteral("4/4"));
                    kbd->setClockProgress(1, korgStylePlayer_->totalBars(), 1, QStringLiteral("A"));
                }
            }
        });
        connect(stb, &BrowserView::deleteRequested, this, [refreshStyleBrowser, stb](int, int absSlot) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot >= 0 && absSlot < files.size()) {
                QFile::remove(dir.filePath(files[absSlot]));
                refreshStyleBrowser(userIdx);
            }
        });


        connect(stb, &BrowserView::importSetRequested, this, [this, stb, refreshStyleBrowser]() {
            const QString setDir = QFileDialog::getExistingDirectory(
                this, QStringLiteral("Selecionar pasta .SET"));
            if (setDir.isEmpty()) return;

            const auto banks = core::SetStyleImporter::scanSetDirectory(setDir);
            if (banks.isEmpty()) {
                QMessageBox::warning(this, QStringLiteral("Importar .SET"),
                                     QStringLiteral("Nenhum arquivo .STY encontrado nesta pasta .SET."));
                return;
            }

            const int initialUser = std::clamp(stb->currentCategoryIndex(), 0, 9);
            SetStyleImportDialog dlg(QFileInfo(setDir).fileName(), initialUser, banks, this);
            if (dlg.exec() != QDialog::Accepted || dlg.selectedStyles().isEmpty()) {
                return;
            }

            const int targetUser = std::clamp(dlg.selectedUserIndex(), 0, 9);
            int totalImported = 0;
            int conflictPolicy = 0; // 0=Ask, 1=YesToAll, 2=NoToAll, 3=CancelAll
            for (const auto& batch : dlg.selectedBatches()) {
                if (conflictPolicy == 3) break;
                const int startSlot = std::clamp(batch.startSlot, 0, 15);
                const auto imported = core::SetStyleImporter::importSelectedStyles(
                    batch.styles, targetUser, QString(), startSlot,
                    [this, &conflictPolicy](int slotIdx, const QString& existingFile) {
                        if (conflictPolicy == 1) return core::SlotConflictAction::Overwrite;
                        if (conflictPolicy == 2) return core::SlotConflictAction::Skip;
                        if (conflictPolicy == 3) return core::SlotConflictAction::Cancel;

                        QMessageBox box(this);
                        box.setWindowTitle(QStringLiteral("Slot já ocupado"));
                        box.setText(QStringLiteral("Slot %1 já tem %2. Sobrescrever?")
                                        .arg(slotIdx + 1)
                                        .arg(QFileInfo(existingFile).completeBaseName()));
                        box.setIcon(QMessageBox::Question);
                        box.setStandardButtons(
                            QMessageBox::Yes | QMessageBox::YesToAll |
                            QMessageBox::No | QMessageBox::NoToAll |
                            QMessageBox::Cancel);
                        box.setStyleSheet(QStringLiteral(
                            "QMessageBox { background-color: #1c2026; color: #e6e8ec; }"
                            "QLabel { color: #e6e8ec; }"
                            "QPushButton { background-color: #2e333d; color: #e6e8ec; border: 1px solid #3e4552; border-radius: 4px; padding: 5px 12px; }"));
                        const int res = box.exec();
                        if (res == QMessageBox::Yes) return core::SlotConflictAction::Overwrite;
                        if (res == QMessageBox::YesToAll) {
                            conflictPolicy = 1;
                            return core::SlotConflictAction::Overwrite;
                        }
                        if (res == QMessageBox::No) return core::SlotConflictAction::Skip;
                        if (res == QMessageBox::NoToAll) {
                            conflictPolicy = 2;
                            return core::SlotConflictAction::Skip;
                        }
                        conflictPolicy = 3;
                        return core::SlotConflictAction::Cancel;
                    });
                totalImported += imported.size();
            }
            refreshStyleBrowser(targetUser);
            if (!dlg.selectedBatches().isEmpty() && !dlg.selectedBatches().first().styles.isEmpty()) {
                const QString firstName = dlg.selectedBatches().first().styles.first().styleName;
                const int firstSlot = std::clamp(dlg.selectedBatches().first().startSlot, 0, 15);
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(targetUser);
                lcdPanel_->setStyleStateText(QStringLiteral("%1 [Draft]").arg(firstName));
                if (auto* kbd = lcdPanel_->kbdSetView()) {
                    kbd->setBankAndMeterText(
                        QStringLiteral("U%1 - %2").arg(targetUser + 1).arg(cats.value(firstSlot)),
                        QStringLiteral("4/4"));
                }
            }
        });
    }

    if (auto* sb = lcdPanel_->soundBrowser()) {
                static const char* kPartNames[4] = {"UP1 (Ch 1)", "UP2 (Ch 2)", "UP3 (Ch 3)", "LOW (Ch 4)"};
                const QString lbl = (partIdx >= 0 && partIdx < 4) ? QString("Destino: %1").arg(kPartNames[partIdx]) : QStringLiteral("Destino: Voice");
                sb->setTargetContextLabel(lbl);
            }
            openChannelPresetPicker(partIdx, true);
        });
    }
    connect(mixerPanel, &MixerPanel::voicePresetRequested, this, [this, activeBrowserChannel, activeBrowserIsVoice, openChannelPresetPicker](int layer) {
        *activeBrowserChannel = layer;
        *activeBrowserIsVoice = true;
        if (auto* stb = lcdPanel_->styleBrowser()) {
        auto refreshStyleBrowser = [this, stb](int catIdx, int bankIdx = -1) {
            const int userIdx = std::clamp(catIdx, 0, 9);
            const int slotIdx = std::clamp(bankIdx >= 0 ? bankIdx : stb->currentBankIndex(), 0, 15);
            stb->setBankNames(core::SetStyleImporter::loadCategoryNames(userIdx));
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(slotIdx + 1));
            QStringList names;
            if (dir.exists()) {
                const QStringList files = dir.entryList(
                    {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                    QDir::Files | QDir::Readable, QDir::Name);
                for (const QString& f : files) {
                    const QString fp = dir.filePath(f);
                    names.append(QStringLiteral("%1 [%2]")
                                     .arg(QFileInfo(f).completeBaseName(),
                                          QStringLiteral("Verified")));
                }
            }
            stb->setItems(names);
            if (names.isEmpty() && lcdPanel_) lcdPanel_->setBpmValue(0);

            // Vazios: desabilita slots (lateral 1..16) e abas (U1..U10) + visual.
            auto dirHasSty = [](const QDir& d) -> bool {
                if (!d.exists()) return false;
                return !d.entryList({QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                                    QDir::Files | QDir::Readable, QDir::Name)
                            .isEmpty();
            };
            const QDir styBase(QStringLiteral("%1/imports/styles").arg(QDir::currentPath()));
            for (int s = 0; s < 16; ++s) {
                const QDir sd(styBase.filePath(
                    QStringLiteral("user_%1/slot_%2").arg(userIdx + 1).arg(s + 1)));
                stb->setBankEnabled(s, dirHasSty(sd));
            }
            for (int u = 0; u < 10; ++u) {
                bool occupied = false;
                for (int s = 0; s < 16 && !occupied; ++s) {
                    const QDir sd(styBase.filePath(
                        QStringLiteral("user_%1/slot_%2").arg(u + 1).arg(s + 1)));
                    occupied = dirHasSty(sd);
                }
                stb->setCategoryEnabled(u, occupied);
            }
        };

        refreshStyleBrowser(0, 0);
        connect(stb, &BrowserView::categorySelected, this, [refreshStyleBrowser, stb](int catIdx) {
            refreshStyleBrowser(catIdx, stb->currentBankIndex());
        });
        connect(stb, &BrowserView::bankSelected, this, [refreshStyleBrowser, stb](int bankIdx) {
            refreshStyleBrowser(stb->currentCategoryIndex(), bankIdx);
        });
        connect(stb, &BrowserView::renameRequested, this, [this, refreshStyleBrowser, stb](int bankIdx, int) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const int slotIdx = std::clamp(bankIdx, 0, 15);
            const QStringList currentNames = core::SetStyleImporter::loadCategoryNames(userIdx);
            bool ok = false;
            const QString newName = QInputDialog::getText(
                this,
                QStringLiteral("Renomear Categoria"),
                QStringLiteral("Nome do Slot %1 em U%2:").arg(slotIdx + 1).arg(userIdx + 1),
                QLineEdit::Normal,
                currentNames.value(slotIdx),
                &ok);
            if (ok && core::SetStyleImporter::saveCategoryName(userIdx, slotIdx, newName)) {
                refreshStyleBrowser(userIdx, slotIdx);
            }
        });
        connect(stb, &BrowserView::itemSelected, this, [this, stb](int, int absSlot) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot >= 0 && absSlot < files.size()) {
                const QString fp = dir.filePath(files[absSlot]);
                const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(userIdx);
                const QString bankLabel = QStringLiteral("U%1 - %2").arg(userIdx + 1).arg(cats.value(std::clamp(stb->currentBankIndex(), 0, 15)));

                int internalIdx = 0;
                QFile mf(fp + QStringLiteral(".meta.json"));
                if (mf.open(QIODevice::ReadOnly)) {
                    internalIdx = QJsonDocument::fromJson(mf.readAll()).object().value(QStringLiteral("internalIndex")).toInt(0);
                }
                loadKorgStyleFile(fp, internalIdx);

                lcdPanel_->setStyleStateText(
                    baseName);
                if (auto* kbd = lcdPanel_->kbdSetView()) {
                    kbd->setBankAndMeterText(bankLabel, QStringLiteral("4/4"));
                    kbd->setClockProgress(1, korgStylePlayer_->totalBars(), 1, QStringLiteral("A"));
                }
            }
        });
        connect(stb, &BrowserView::deleteRequested, this, [refreshStyleBrowser, stb](int, int absSlot) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot >= 0 && absSlot < files.size()) {
                QFile::remove(dir.filePath(files[absSlot]));
                refreshStyleBrowser(userIdx);
            }
        });


        connect(stb, &BrowserView::importSetRequested, this, [this, stb, refreshStyleBrowser]() {
            const QString setDir = QFileDialog::getExistingDirectory(
                this, QStringLiteral("Selecionar pasta .SET"));
            if (setDir.isEmpty()) return;

            const auto banks = core::SetStyleImporter::scanSetDirectory(setDir);
            if (banks.isEmpty()) {
                QMessageBox::warning(this, QStringLiteral("Importar .SET"),
                                     QStringLiteral("Nenhum arquivo .STY encontrado nesta pasta .SET."));
                return;
            }

            const int initialUser = std::clamp(stb->currentCategoryIndex(), 0, 9);
            SetStyleImportDialog dlg(QFileInfo(setDir).fileName(), initialUser, banks, this);
            if (dlg.exec() != QDialog::Accepted || dlg.selectedStyles().isEmpty()) {
                return;
            }

            const int targetUser = std::clamp(dlg.selectedUserIndex(), 0, 9);
            int totalImported = 0;
            int conflictPolicy = 0; // 0=Ask, 1=YesToAll, 2=NoToAll, 3=CancelAll
            for (const auto& batch : dlg.selectedBatches()) {
                if (conflictPolicy == 3) break;
                const int startSlot = std::clamp(batch.startSlot, 0, 15);
                const auto imported = core::SetStyleImporter::importSelectedStyles(
                    batch.styles, targetUser, QString(), startSlot,
                    [this, &conflictPolicy](int slotIdx, const QString& existingFile) {
                        if (conflictPolicy == 1) return core::SlotConflictAction::Overwrite;
                        if (conflictPolicy == 2) return core::SlotConflictAction::Skip;
                        if (conflictPolicy == 3) return core::SlotConflictAction::Cancel;

                        QMessageBox box(this);
                        box.setWindowTitle(QStringLiteral("Slot já ocupado"));
                        box.setText(QStringLiteral("Slot %1 já tem %2. Sobrescrever?")
                                        .arg(slotIdx + 1)
                                        .arg(QFileInfo(existingFile).completeBaseName()));
                        box.setIcon(QMessageBox::Question);
                        box.setStandardButtons(
                            QMessageBox::Yes | QMessageBox::YesToAll |
                            QMessageBox::No | QMessageBox::NoToAll |
                            QMessageBox::Cancel);
                        box.setStyleSheet(QStringLiteral(
                            "QMessageBox { background-color: #1c2026; color: #e6e8ec; }"
                            "QLabel { color: #e6e8ec; }"
                            "QPushButton { background-color: #2e333d; color: #e6e8ec; border: 1px solid #3e4552; border-radius: 4px; padding: 5px 12px; }"));
                        const int res = box.exec();
                        if (res == QMessageBox::Yes) return core::SlotConflictAction::Overwrite;
                        if (res == QMessageBox::YesToAll) {
                            conflictPolicy = 1;
                            return core::SlotConflictAction::Overwrite;
                        }
                        if (res == QMessageBox::No) return core::SlotConflictAction::Skip;
                        if (res == QMessageBox::NoToAll) {
                            conflictPolicy = 2;
                            return core::SlotConflictAction::Skip;
                        }
                        conflictPolicy = 3;
                        return core::SlotConflictAction::Cancel;
                    });
                totalImported += imported.size();
            }
            refreshStyleBrowser(targetUser);
            if (!dlg.selectedBatches().isEmpty() && !dlg.selectedBatches().first().styles.isEmpty()) {
                const QString firstName = dlg.selectedBatches().first().styles.first().styleName;
                const int firstSlot = std::clamp(dlg.selectedBatches().first().startSlot, 0, 15);
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(targetUser);
                lcdPanel_->setStyleStateText(QStringLiteral("%1 [Draft]").arg(firstName));
                if (auto* kbd = lcdPanel_->kbdSetView()) {
                    kbd->setBankAndMeterText(
                        QStringLiteral("U%1 - %2").arg(targetUser + 1).arg(cats.value(firstSlot)),
                        QStringLiteral("4/4"));
                }
            }
        });
    }

    if (auto* sb = lcdPanel_->soundBrowser()) {
            static const char* kPartNames[4] = {"UP1 (Ch 1)", "UP2 (Ch 2)", "UP3 (Ch 3)", "LOW (Ch 4)"};
            const QString lbl = (layer >= 0 && layer < 4) ? QString("Destino: %1").arg(kPartNames[layer]) : QStringLiteral("Destino: Voice");
            sb->setTargetContextLabel(lbl);
        }
        openChannelPresetPicker(layer, true);
    });
    connect(mixerPanel, &MixerPanel::midiChannelPresetRequested, this, [this, activeBrowserChannel, activeBrowserIsVoice, openChannelPresetPicker](int ch) {
        *activeBrowserChannel = ch;
        *activeBrowserIsVoice = false;
        if (auto* stb = lcdPanel_->styleBrowser()) {
        auto refreshStyleBrowser = [this, stb](int catIdx, int bankIdx = -1) {
            const int userIdx = std::clamp(catIdx, 0, 9);
            const int slotIdx = std::clamp(bankIdx >= 0 ? bankIdx : stb->currentBankIndex(), 0, 15);
            stb->setBankNames(core::SetStyleImporter::loadCategoryNames(userIdx));
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(slotIdx + 1));
            QStringList names;
            if (dir.exists()) {
                const QStringList files = dir.entryList(
                    {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                    QDir::Files | QDir::Readable, QDir::Name);
                for (const QString& f : files) {
                    const QString fp = dir.filePath(f);
                    names.append(QStringLiteral("%1 [%2]")
                                     .arg(QFileInfo(f).completeBaseName(),
                                          QStringLiteral("Verified")));
                }
            }
            stb->setItems(names);
            if (names.isEmpty() && lcdPanel_) lcdPanel_->setBpmValue(0);

            // Vazios: desabilita slots (lateral 1..16) e abas (U1..U10) + visual.
            auto dirHasSty = [](const QDir& d) -> bool {
                if (!d.exists()) return false;
                return !d.entryList({QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                                    QDir::Files | QDir::Readable, QDir::Name)
                            .isEmpty();
            };
            const QDir styBase(QStringLiteral("%1/imports/styles").arg(QDir::currentPath()));
            for (int s = 0; s < 16; ++s) {
                const QDir sd(styBase.filePath(
                    QStringLiteral("user_%1/slot_%2").arg(userIdx + 1).arg(s + 1)));
                stb->setBankEnabled(s, dirHasSty(sd));
            }
            for (int u = 0; u < 10; ++u) {
                bool occupied = false;
                for (int s = 0; s < 16 && !occupied; ++s) {
                    const QDir sd(styBase.filePath(
                        QStringLiteral("user_%1/slot_%2").arg(u + 1).arg(s + 1)));
                    occupied = dirHasSty(sd);
                }
                stb->setCategoryEnabled(u, occupied);
            }
        };

        refreshStyleBrowser(0, 0);
        connect(stb, &BrowserView::categorySelected, this, [refreshStyleBrowser, stb](int catIdx) {
            refreshStyleBrowser(catIdx, stb->currentBankIndex());
        });
        connect(stb, &BrowserView::bankSelected, this, [refreshStyleBrowser, stb](int bankIdx) {
            refreshStyleBrowser(stb->currentCategoryIndex(), bankIdx);
        });
        connect(stb, &BrowserView::renameRequested, this, [this, refreshStyleBrowser, stb](int bankIdx, int) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const int slotIdx = std::clamp(bankIdx, 0, 15);
            const QStringList currentNames = core::SetStyleImporter::loadCategoryNames(userIdx);
            bool ok = false;
            const QString newName = QInputDialog::getText(
                this,
                QStringLiteral("Renomear Categoria"),
                QStringLiteral("Nome do Slot %1 em U%2:").arg(slotIdx + 1).arg(userIdx + 1),
                QLineEdit::Normal,
                currentNames.value(slotIdx),
                &ok);
            if (ok && core::SetStyleImporter::saveCategoryName(userIdx, slotIdx, newName)) {
                refreshStyleBrowser(userIdx, slotIdx);
            }
        });
        connect(stb, &BrowserView::itemSelected, this, [this, stb](int, int absSlot) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot >= 0 && absSlot < files.size()) {
                const QString fp = dir.filePath(files[absSlot]);
                const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(userIdx);
                const QString bankLabel = QStringLiteral("U%1 - %2").arg(userIdx + 1).arg(cats.value(std::clamp(stb->currentBankIndex(), 0, 15)));

                int internalIdx = 0;
                QFile mf(fp + QStringLiteral(".meta.json"));
                if (mf.open(QIODevice::ReadOnly)) {
                    internalIdx = QJsonDocument::fromJson(mf.readAll()).object().value(QStringLiteral("internalIndex")).toInt(0);
                }
                loadKorgStyleFile(fp, internalIdx);

                lcdPanel_->setStyleStateText(
                    baseName);
                if (auto* kbd = lcdPanel_->kbdSetView()) {
                    kbd->setBankAndMeterText(bankLabel, QStringLiteral("4/4"));
                    kbd->setClockProgress(1, korgStylePlayer_->totalBars(), 1, QStringLiteral("A"));
                }
            }
        });
        connect(stb, &BrowserView::deleteRequested, this, [refreshStyleBrowser, stb](int, int absSlot) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot >= 0 && absSlot < files.size()) {
                QFile::remove(dir.filePath(files[absSlot]));
                refreshStyleBrowser(userIdx);
            }
        });


        connect(stb, &BrowserView::importSetRequested, this, [this, stb, refreshStyleBrowser]() {
            const QString setDir = QFileDialog::getExistingDirectory(
                this, QStringLiteral("Selecionar pasta .SET"));
            if (setDir.isEmpty()) return;

            const auto banks = core::SetStyleImporter::scanSetDirectory(setDir);
            if (banks.isEmpty()) {
                QMessageBox::warning(this, QStringLiteral("Importar .SET"),
                                     QStringLiteral("Nenhum arquivo .STY encontrado nesta pasta .SET."));
                return;
            }

            const int initialUser = std::clamp(stb->currentCategoryIndex(), 0, 9);
            SetStyleImportDialog dlg(QFileInfo(setDir).fileName(), initialUser, banks, this);
            if (dlg.exec() != QDialog::Accepted || dlg.selectedStyles().isEmpty()) {
                return;
            }

            const int targetUser = std::clamp(dlg.selectedUserIndex(), 0, 9);
            int totalImported = 0;
            int conflictPolicy = 0; // 0=Ask, 1=YesToAll, 2=NoToAll, 3=CancelAll
            for (const auto& batch : dlg.selectedBatches()) {
                if (conflictPolicy == 3) break;
                const int startSlot = std::clamp(batch.startSlot, 0, 15);
                const auto imported = core::SetStyleImporter::importSelectedStyles(
                    batch.styles, targetUser, QString(), startSlot,
                    [this, &conflictPolicy](int slotIdx, const QString& existingFile) {
                        if (conflictPolicy == 1) return core::SlotConflictAction::Overwrite;
                        if (conflictPolicy == 2) return core::SlotConflictAction::Skip;
                        if (conflictPolicy == 3) return core::SlotConflictAction::Cancel;

                        QMessageBox box(this);
                        box.setWindowTitle(QStringLiteral("Slot já ocupado"));
                        box.setText(QStringLiteral("Slot %1 já tem %2. Sobrescrever?")
                                        .arg(slotIdx + 1)
                                        .arg(QFileInfo(existingFile).completeBaseName()));
                        box.setIcon(QMessageBox::Question);
                        box.setStandardButtons(
                            QMessageBox::Yes | QMessageBox::YesToAll |
                            QMessageBox::No | QMessageBox::NoToAll |
                            QMessageBox::Cancel);
                        box.setStyleSheet(QStringLiteral(
                            "QMessageBox { background-color: #1c2026; color: #e6e8ec; }"
                            "QLabel { color: #e6e8ec; }"
                            "QPushButton { background-color: #2e333d; color: #e6e8ec; border: 1px solid #3e4552; border-radius: 4px; padding: 5px 12px; }"));
                        const int res = box.exec();
                        if (res == QMessageBox::Yes) return core::SlotConflictAction::Overwrite;
                        if (res == QMessageBox::YesToAll) {
                            conflictPolicy = 1;
                            return core::SlotConflictAction::Overwrite;
                        }
                        if (res == QMessageBox::No) return core::SlotConflictAction::Skip;
                        if (res == QMessageBox::NoToAll) {
                            conflictPolicy = 2;
                            return core::SlotConflictAction::Skip;
                        }
                        conflictPolicy = 3;
                        return core::SlotConflictAction::Cancel;
                    });
                totalImported += imported.size();
            }
            refreshStyleBrowser(targetUser);
            if (!dlg.selectedBatches().isEmpty() && !dlg.selectedBatches().first().styles.isEmpty()) {
                const QString firstName = dlg.selectedBatches().first().styles.first().styleName;
                const int firstSlot = std::clamp(dlg.selectedBatches().first().startSlot, 0, 15);
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(targetUser);
                lcdPanel_->setStyleStateText(QStringLiteral("%1 [Draft]").arg(firstName));
                if (auto* kbd = lcdPanel_->kbdSetView()) {
                    kbd->setBankAndMeterText(
                        QStringLiteral("U%1 - %2").arg(targetUser + 1).arg(cats.value(firstSlot)),
                        QStringLiteral("4/4"));
                }
            }
        });
    }

    if (auto* sb = lcdPanel_->soundBrowser()) {
            sb->setTargetContextLabel(QString("Destino: MIDI CH %1").arg(ch + 1));
        }
        openChannelPresetPicker(ch, false);
    });
    midiLibraryManager_ = std::make_unique<core::MidiLibraryManager>();
    bool hasSavedCatalog = false;
    {
        const QString appDataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        if (!appDataDir.isEmpty()) {
            QDir().mkpath(appDataDir);
            const QString catPath = appDataDir + "/catalog.json";
            libraryController_->setPersistencePath(catPath.toStdString());
            hasSavedCatalog = QFileInfo::exists(catPath);
            midiLibraryManager_->setPersistencePath((appDataDir + "/midi_library.json").toStdString());
            midiLibraryManager_->loadState();
        }
    }
    if (auto* mpv = lcdPanel_->midiPlayerView()) {
        mpv->setLibraryManager(midiLibraryManager_.get());

        midiFilePlayer_ = std::make_unique<core::MidiFilePlayer>();
        auto midiActivity = std::make_shared<std::array<std::atomic<int>, 16>>();
        auto midiInstNames = std::make_shared<std::array<QString, 16>>();
        auto midiUserVolOverride = std::make_shared<std::array<std::atomic<bool>, 16>>();
        auto midiUiPendingVol = std::make_shared<std::array<std::atomic<int>, 16>>();
        for (auto& v : *midiUiPendingVol) v.store(-1, std::memory_order_relaxed);
        auto midiInstMutex = std::make_shared<std::mutex>();
        auto refreshMidiChannelNames = [this, midiInstNames, midiInstMutex]() {
            if (!libraryController_) return;
            std::lock_guard<std::mutex> lock(*midiInstMutex);
            for (int ch = 0; ch < 16; ++ch) {
                const std::string pName = libraryController_->channelPresetName(ch);
                if (!pName.empty()) {
                    (*midiInstNames)[static_cast<std::size_t>(ch)] = QString::fromStdString(pName);
                }
            }
        };
        connect(mpv, &MidiPlayerView::outputTargetSelected, this, [this, mpv](int idx) {
            if (korgRouter_) {
                if (idx == 0 && korgRouter_->outputTarget() == midi::OutputTarget::ExternalKorgMidi) {
                    korgRouter_->panicActiveChannels();
                }
                korgRouter_->setOutputTarget(idx == 1 ? midi::OutputTarget::ExternalKorgMidi : midi::OutputTarget::InternalSF2);
            }
            mpv->setOutputTargetState(idx);
            if (auto* av = lcdPanel_->audioView()) {
                av->setOutputTargetState(idx);
            }
        });

        auto dispatchMidiEvent = [this, midiActivity, midiInstNames, midiUserVolOverride, midiUiPendingVol, midiInstMutex](const core::MidiFileEvent& ev) {
            const bool korgMode = korgRouter_ && (korgRouter_->outputTarget() == midi::OutputTarget::ExternalKorgMidi);
            if (korgMode) {
                if (ev.type == core::MidiFileEventType::NoteOn && ev.channel < 16) {
                    (*midiActivity)[ev.channel].store(static_cast<int>(ev.data2) * 100 / 127, std::memory_order_relaxed);
                } else if (ev.type == core::MidiFileEventType::ControlChange && ev.data1 == 7 && ev.channel < 16) {
                    if (!(*midiUserVolOverride)[ev.channel].load(std::memory_order_relaxed)) {
                        (*midiUiPendingVol)[ev.channel].store(ev.data2, std::memory_order_relaxed);
                    } else {
                        return; // preserve user's volume override on Korg channel too
                    }
                } else if (ev.type == core::MidiFileEventType::ProgramChange && ev.channel < 16) {
                    if (!korgRouter_->hasChannelKorgPresetOverride(ev.channel)) {
                        std::lock_guard<std::mutex> lock(*midiInstMutex);
                        (*midiInstNames)[ev.channel] = QString("Korg Prog %1").arg(ev.data1);
                    }
                }
                korgRouter_->dispatchMidiFileEvent(ev);
                return;
            }
            if (!libraryController_) return;
            switch (ev.type) {
                case core::MidiFileEventType::NoteOn:
                    if (ev.channel < 16) {
                        (*midiActivity)[ev.channel].store(static_cast<int>(ev.data2) * 100 / 127, std::memory_order_relaxed);
                    }
                    libraryController_->noteOn(ev.channel, ev.data1, static_cast<float>(ev.data2) / 127.0f);
                    break;
                case core::MidiFileEventType::NoteOff:
                    libraryController_->noteOff(ev.channel, ev.data1);
                    break;
                case core::MidiFileEventType::ControlChange:
                    if (ev.data1 == 7 && ev.channel < 16) {
                        if (!(*midiUserVolOverride)[ev.channel].load(std::memory_order_relaxed)) {
                            libraryController_->setMidiChannelVolume(ev.channel, ev.data2);
                            (*midiUiPendingVol)[ev.channel].store(ev.data2, std::memory_order_relaxed);
                        }
                    } else {
                        libraryController_->controlChange(ev.channel, ev.data1, ev.data2);
                    }
                    break;
                case core::MidiFileEventType::ProgramChange: {
                    libraryController_->selectPatchOnChannel(ev.channel, core::MidiAddress{0, 0, ev.data1});
                    if (ev.channel < 16) {
                        const std::string pName = libraryController_->channelPresetName(ev.channel);
                        std::lock_guard<std::mutex> lock(*midiInstMutex);
                        (*midiInstNames)[ev.channel] = pName.empty()
                            ? QString("Prog %1").arg(ev.data1)
                            : QString::fromStdString(pName);
                    }
                    break;
                }
                case core::MidiFileEventType::PitchBend:
                    libraryController_->pitchBend(ev.channel, ev.pitch14);
                    break;
            }
        };

        auto applyInitialMidiStates = [this, mixerPanel, midiUserVolOverride, midiUiPendingVol, refreshMidiChannelNames]() {
            if (!midiFilePlayer_ || !libraryController_) return;
            for (auto& ov : *midiUserVolOverride) ov.store(false, std::memory_order_relaxed);
            for (auto& pv : *midiUiPendingVol) pv.store(-1, std::memory_order_relaxed);
            if (korgRouter_) {
                korgRouter_->clearAllChannelKorgPresetOverrides();
            }
            libraryController_->initMidiPlayerChannels();
            const auto states = midiFilePlayer_->initialChannelStates();
            const bool korgMode = korgRouter_ && (korgRouter_->outputTarget() == midi::OutputTarget::ExternalKorgMidi);
            for (int ch = 0; ch < 16; ++ch) {
                const auto& st = states[static_cast<std::size_t>(ch)];
                libraryController_->setMidiChannelVolume(ch, st.volume);
                mixerPanel->setMidiChannelVolume(ch, st.volume);
                if (korgMode && korgRouter_) {
                    korgRouter_->dispatchMidiFileEvent(core::MidiFileEvent{
                        0.0, core::MidiFileEventType::ControlChange, static_cast<std::uint8_t>(ch), 7, static_cast<std::uint8_t>(st.volume), 8192});
                    if (st.program >= 0) {
                        korgRouter_->sendBankAndProgram(ch, st.msb, st.lsb, st.program);
                    }
                } else if (st.program >= 0) {
                    libraryController_->selectPatchOnChannel(ch, core::MidiAddress{
                        static_cast<std::uint8_t>(st.msb),
                        static_cast<std::uint8_t>(st.lsb),
                        static_cast<std::uint8_t>(st.program)});
                }
            }
            refreshMidiChannelNames();
        };

        connect(mpv, &MidiPlayerView::midiFileSelected, this, [this, mpv, dispatchMidiEvent, applyInitialMidiStates](const QString& path) {
            midiFilePlayer_->stop(dispatchMidiEvent);
            if (midiFilePlayer_->loadFile(path.toStdString())) {
                applyInitialMidiStates();
                mpv->setPlaybackProgress(0.0, midiFilePlayer_->durationSeconds(), midiFilePlayer_->bpm(),
                    QString::fromStdString(midiFilePlayer_->lyricsText()));
            }
        });

        connect(mpv, &MidiPlayerView::playFileRequested, this, [this, mpv, dispatchMidiEvent, applyInitialMidiStates](const QString& path) {
            midiFilePlayer_->stop(dispatchMidiEvent);
            if (midiFilePlayer_->loadFile(path.toStdString())) {
                applyInitialMidiStates();
                midiFilePlayer_->play();
                mpv->setPlaybackProgress(0.0, midiFilePlayer_->durationSeconds(), midiFilePlayer_->bpm(),
                    QString::fromStdString(midiFilePlayer_->lyricsText()));
            }
        });
        connect(mpv, &MidiPlayerView::pauseRequested, this, [this]() {
            if (midiFilePlayer_->isPlaying()) {
                midiFilePlayer_->pause();
                if (korgRouter_ && korgRouter_->outputTarget() == midi::OutputTarget::ExternalKorgMidi) {
                    korgRouter_->panicActiveChannels();
                }
            } else {
                midiFilePlayer_->play();
            }
        });
        connect(mpv, &MidiPlayerView::stopRequested, this, [this, mpv, dispatchMidiEvent]() {
            midiFilePlayer_->stop(dispatchMidiEvent);
            if (korgRouter_ && korgRouter_->outputTarget() == midi::OutputTarget::ExternalKorgMidi) {
                korgRouter_->panicActiveChannels();
            }
            mpv->setPlaybackProgress(0.0, midiFilePlayer_->durationSeconds(), midiFilePlayer_->bpm(), QString{});
        });
        connect(mpv, &MidiPlayerView::seekRequested, this, [this, mpv, dispatchMidiEvent](double ratio) {
            midiFilePlayer_->seek(ratio * midiFilePlayer_->durationSeconds(), dispatchMidiEvent);
            mpv->setPlaybackProgress(midiFilePlayer_->currentTimeSeconds(), midiFilePlayer_->durationSeconds(),
                midiFilePlayer_->bpm(), QString{});
        });

        connect(mixerPanel, &MixerPanel::midiChannelVolumeChanged, this, [this, midiUserVolOverride](int ch, int vol) {
            if (ch >= 0 && ch < 16) {
                (*midiUserVolOverride)[static_cast<std::size_t>(ch)].store(true, std::memory_order_relaxed);
            }
            if (libraryController_) libraryController_->setMidiChannelVolume(ch, vol);
            // Reuso do MIXER MIDI 16: canais 8..15 (CH 9..16) tambem controlam as trilhas Korg.
            if (korgStylePlayer_ && ch >= 8 && ch <= 15) {
                korgStylePlayer_->setTrackVolumeByChannel(ch, vol);
            }
        });
        connect(mixerPanel, &MixerPanel::midiChannelMuteToggled, this, [this](int ch, bool muted) {
            if (ch >= 0 && ch < 16) midiMixMute_[static_cast<std::size_t>(ch)] = muted;
            if (libraryController_) libraryController_->setMidiChannelMute(ch, muted);
            refreshKorgMixerMutes();
        });
        connect(mixerPanel, &MixerPanel::midiChannelSoloToggled, this, [this](int ch, bool soloed) {
            if (ch >= 0 && ch < 16) midiMixSolo_[static_cast<std::size_t>(ch)] = soloed;
            if (libraryController_) libraryController_->setMidiChannelSolo(ch, soloed);
            refreshKorgMixerMutes();
        });

        if (auto* menuView = lcdPanel_->menuView()) {
            connect(menuView, &MenuView::importSf2Requested, this, [refreshMidiChannelNames](const QString&, int) {
                refreshMidiChannelNames();
            });
            connect(menuView, &MenuView::removeLibraryRequested, this, [refreshMidiChannelNames](const QString&) {
                refreshMidiChannelNames();
            });
        }

        midiThreadStop_.store(false, std::memory_order_relaxed);
        midiSchedulerThread_ = std::thread([this, dispatchMidiEvent]() {
            std::uint64_t lastAudioFrames = audio_.totalFramesProcessed();
            while (!midiThreadStop_.load(std::memory_order_relaxed)) {
                const std::uint64_t curFrames = audio_.totalFramesProcessed();
                const std::uint64_t deltaFrames = (curFrames >= lastAudioFrames) ? (curFrames - lastAudioFrames) : 0;
                lastAudioFrames = curFrames;
                if (deltaFrames > 0 && midiFilePlayer_ && midiFilePlayer_->isPlaying()) {
                    const std::uint32_t sr = audio_.sampleRate();
                    midiFilePlayer_->advanceFrames(deltaFrames, sr > 0 ? sr : 48000, dispatchMidiEvent);
                    if (!midiFilePlayer_->isPlaying() && korgRouter_ &&
                        korgRouter_->outputTarget() == midi::OutputTarget::ExternalKorgMidi) {
                        korgRouter_->panicActiveChannels();
                    }
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        });

        midiPlaybackTimer_ = new QTimer(this);
        connect(midiPlaybackTimer_, &QTimer::timeout, this, [this, mpv, mixerPanel, midiActivity, midiUiPendingVol, midiInstNames, midiInstMutex]() {
            for (int ch = 0; ch < 16; ++ch) {
                const int lvl = (*midiActivity)[static_cast<std::size_t>(ch)].load(std::memory_order_relaxed);
                mixerPanel->setMidiChannelActivity(ch, lvl);
                (*midiActivity)[static_cast<std::size_t>(ch)].store(static_cast<int>(lvl * 0.7), std::memory_order_relaxed);
                const int pVol = (*midiUiPendingVol)[static_cast<std::size_t>(ch)].exchange(-1, std::memory_order_relaxed);
                if (pVol >= 0) {
                    mixerPanel->setMidiChannelVolume(ch, pVol);
                }
            }
            {
                std::lock_guard<std::mutex> lock(*midiInstMutex);
                for (int ch = 0; ch < 16; ++ch) {
                    if (!(*midiInstNames)[static_cast<std::size_t>(ch)].isEmpty()) {
                        mixerPanel->setMidiChannelInstrument(ch, (*midiInstNames)[static_cast<std::size_t>(ch)]);
                    }
                }
            }
            if (!midiFilePlayer_ || !midiFilePlayer_->isPlaying()) return;
            mpv->setPlaybackProgress(midiFilePlayer_->currentTimeSeconds(), midiFilePlayer_->durationSeconds(),
                midiFilePlayer_->bpm(), QString::fromStdString(midiFilePlayer_->lyricsText()));
        });
        midiPlaybackTimer_->start(30);
    }

    auto refreshSoundBrowserBank = [this](int userIdx, int familyIdx) {
        auto* sb = lcdPanel_->soundBrowser();
        if (!sb || !libraryController_) {
            return;
        }
        QStringList labels;
        for (const auto& patch : libraryController_->getSlotList(userIdx, familyIdx)) {
            labels.append(QString("%1 [%2:%3:%4]")
                .arg(QString::fromStdString(patch.name))
                .arg(patch.address.msb)
                .arg(patch.address.lsb)
                .arg(patch.address.program));
        }
        sb->setItems(labels);
    };

    if (auto* menuView = lcdPanel_->menuView()) {
        auto refreshPackList = [this, menuView]() {
            std::vector<PackLibraryRow> rows;
            int totalPresets = 0;
            for (const auto& meta : libraryController_->listLoadedPacks()) {
                rows.push_back(PackLibraryRow{
                    QString::fromStdString(meta.libraryId),
                    QString::fromStdString(meta.displayName),
                    meta.presetCount,
                    meta.targetUserIndex,
                    meta.priority,
                    meta.available,
                    meta.isHardwareKorg});
                totalPresets += meta.presetCount;
            }
            menuView->setLibraries(rows);
            if (rows.empty()) {
                menuView->setImportStatus("Estado: Vazio (nenhum .sf2 carregado)", "#90a4ae");
            } else {
                menuView->setImportStatus(
                    QString("Estado: %1 biblioteca(s) ativa(s) • %2 presets").arg(rows.size()).arg(totalPresets),
                    "#69f0ae");
            }
        };

        connect(menuView, &MenuView::importSf2Requested, this,
            [this, menuView, refreshSoundBrowserBank, refreshPackList](const QString& filePath, int targetUserIndex) {
            const QString fileName = QFileInfo(filePath).fileName();
            menuView->setLoadingState(true, fileName);

            libraryController_->importLibraryAsync(filePath.toStdString(), targetUserIndex,
                [this, menuView, refreshSoundBrowserBank, refreshPackList](bool ok, std::size_t) {
                QMetaObject::invokeMethod(this, [this, menuView, refreshSoundBrowserBank, refreshPackList, ok]() {
                    menuView->setLoadingState(false);
                    if (!ok) {
                        menuView->setImportStatus("Estado: Erro ao carregar .sf2 (bibliotecas anteriores preservadas)", "#ef5350");
                        return;
                    }
                    if (auto* stb = lcdPanel_->styleBrowser()) {
        auto refreshStyleBrowser = [this, stb](int catIdx, int bankIdx = -1) {
            const int userIdx = std::clamp(catIdx, 0, 9);
            const int slotIdx = std::clamp(bankIdx >= 0 ? bankIdx : stb->currentBankIndex(), 0, 15);
            stb->setBankNames(core::SetStyleImporter::loadCategoryNames(userIdx));
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(slotIdx + 1));
            QStringList names;
            if (dir.exists()) {
                const QStringList files = dir.entryList(
                    {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                    QDir::Files | QDir::Readable, QDir::Name);
                for (const QString& f : files) {
                    const QString fp = dir.filePath(f);
                    names.append(QStringLiteral("%1 [%2]")
                                     .arg(QFileInfo(f).completeBaseName(),
                                          QStringLiteral("Verified")));
                }
            }
            stb->setItems(names);
            if (names.isEmpty() && lcdPanel_) lcdPanel_->setBpmValue(0);

            // Vazios: desabilita slots (lateral 1..16) e abas (U1..U10) + visual.
            auto dirHasSty = [](const QDir& d) -> bool {
                if (!d.exists()) return false;
                return !d.entryList({QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                                    QDir::Files | QDir::Readable, QDir::Name)
                            .isEmpty();
            };
            const QDir styBase(QStringLiteral("%1/imports/styles").arg(QDir::currentPath()));
            for (int s = 0; s < 16; ++s) {
                const QDir sd(styBase.filePath(
                    QStringLiteral("user_%1/slot_%2").arg(userIdx + 1).arg(s + 1)));
                stb->setBankEnabled(s, dirHasSty(sd));
            }
            for (int u = 0; u < 10; ++u) {
                bool occupied = false;
                for (int s = 0; s < 16 && !occupied; ++s) {
                    const QDir sd(styBase.filePath(
                        QStringLiteral("user_%1/slot_%2").arg(u + 1).arg(s + 1)));
                    occupied = dirHasSty(sd);
                }
                stb->setCategoryEnabled(u, occupied);
            }
        };

        refreshStyleBrowser(0, 0);
        connect(stb, &BrowserView::categorySelected, this, [refreshStyleBrowser, stb](int catIdx) {
            refreshStyleBrowser(catIdx, stb->currentBankIndex());
        });
        connect(stb, &BrowserView::bankSelected, this, [refreshStyleBrowser, stb](int bankIdx) {
            refreshStyleBrowser(stb->currentCategoryIndex(), bankIdx);
        });
        connect(stb, &BrowserView::renameRequested, this, [this, refreshStyleBrowser, stb](int bankIdx, int) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const int slotIdx = std::clamp(bankIdx, 0, 15);
            const QStringList currentNames = core::SetStyleImporter::loadCategoryNames(userIdx);
            bool ok = false;
            const QString newName = QInputDialog::getText(
                this,
                QStringLiteral("Renomear Categoria"),
                QStringLiteral("Nome do Slot %1 em U%2:").arg(slotIdx + 1).arg(userIdx + 1),
                QLineEdit::Normal,
                currentNames.value(slotIdx),
                &ok);
            if (ok && core::SetStyleImporter::saveCategoryName(userIdx, slotIdx, newName)) {
                refreshStyleBrowser(userIdx, slotIdx);
            }
        });
        connect(stb, &BrowserView::itemSelected, this, [this, stb](int, int absSlot) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot >= 0 && absSlot < files.size()) {
                const QString fp = dir.filePath(files[absSlot]);
                const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(userIdx);
                const QString bankLabel = QStringLiteral("U%1 - %2").arg(userIdx + 1).arg(cats.value(std::clamp(stb->currentBankIndex(), 0, 15)));

                int internalIdx = 0;
                QFile mf(fp + QStringLiteral(".meta.json"));
                if (mf.open(QIODevice::ReadOnly)) {
                    internalIdx = QJsonDocument::fromJson(mf.readAll()).object().value(QStringLiteral("internalIndex")).toInt(0);
                }
                loadKorgStyleFile(fp, internalIdx);

                lcdPanel_->setStyleStateText(
                    baseName);
                if (auto* kbd = lcdPanel_->kbdSetView()) {
                    kbd->setBankAndMeterText(bankLabel, QStringLiteral("4/4"));
                    kbd->setClockProgress(1, korgStylePlayer_->totalBars(), 1, QStringLiteral("A"));
                }
            }
        });
        connect(stb, &BrowserView::deleteRequested, this, [refreshStyleBrowser, stb](int, int absSlot) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot >= 0 && absSlot < files.size()) {
                QFile::remove(dir.filePath(files[absSlot]));
                refreshStyleBrowser(userIdx);
            }
        });


        connect(stb, &BrowserView::importSetRequested, this, [this, stb, refreshStyleBrowser]() {
            const QString setDir = QFileDialog::getExistingDirectory(
                this, QStringLiteral("Selecionar pasta .SET"));
            if (setDir.isEmpty()) return;

            const auto banks = core::SetStyleImporter::scanSetDirectory(setDir);
            if (banks.isEmpty()) {
                QMessageBox::warning(this, QStringLiteral("Importar .SET"),
                                     QStringLiteral("Nenhum arquivo .STY encontrado nesta pasta .SET."));
                return;
            }

            const int initialUser = std::clamp(stb->currentCategoryIndex(), 0, 9);
            SetStyleImportDialog dlg(QFileInfo(setDir).fileName(), initialUser, banks, this);
            if (dlg.exec() != QDialog::Accepted || dlg.selectedStyles().isEmpty()) {
                return;
            }

            const int targetUser = std::clamp(dlg.selectedUserIndex(), 0, 9);
            int totalImported = 0;
            int conflictPolicy = 0; // 0=Ask, 1=YesToAll, 2=NoToAll, 3=CancelAll
            for (const auto& batch : dlg.selectedBatches()) {
                if (conflictPolicy == 3) break;
                const int startSlot = std::clamp(batch.startSlot, 0, 15);
                const auto imported = core::SetStyleImporter::importSelectedStyles(
                    batch.styles, targetUser, QString(), startSlot,
                    [this, &conflictPolicy](int slotIdx, const QString& existingFile) {
                        if (conflictPolicy == 1) return core::SlotConflictAction::Overwrite;
                        if (conflictPolicy == 2) return core::SlotConflictAction::Skip;
                        if (conflictPolicy == 3) return core::SlotConflictAction::Cancel;

                        QMessageBox box(this);
                        box.setWindowTitle(QStringLiteral("Slot já ocupado"));
                        box.setText(QStringLiteral("Slot %1 já tem %2. Sobrescrever?")
                                        .arg(slotIdx + 1)
                                        .arg(QFileInfo(existingFile).completeBaseName()));
                        box.setIcon(QMessageBox::Question);
                        box.setStandardButtons(
                            QMessageBox::Yes | QMessageBox::YesToAll |
                            QMessageBox::No | QMessageBox::NoToAll |
                            QMessageBox::Cancel);
                        box.setStyleSheet(QStringLiteral(
                            "QMessageBox { background-color: #1c2026; color: #e6e8ec; }"
                            "QLabel { color: #e6e8ec; }"
                            "QPushButton { background-color: #2e333d; color: #e6e8ec; border: 1px solid #3e4552; border-radius: 4px; padding: 5px 12px; }"));
                        const int res = box.exec();
                        if (res == QMessageBox::Yes) return core::SlotConflictAction::Overwrite;
                        if (res == QMessageBox::YesToAll) {
                            conflictPolicy = 1;
                            return core::SlotConflictAction::Overwrite;
                        }
                        if (res == QMessageBox::No) return core::SlotConflictAction::Skip;
                        if (res == QMessageBox::NoToAll) {
                            conflictPolicy = 2;
                            return core::SlotConflictAction::Skip;
                        }
                        conflictPolicy = 3;
                        return core::SlotConflictAction::Cancel;
                    });
                totalImported += imported.size();
            }
            refreshStyleBrowser(targetUser);
            if (!dlg.selectedBatches().isEmpty() && !dlg.selectedBatches().first().styles.isEmpty()) {
                const QString firstName = dlg.selectedBatches().first().styles.first().styleName;
                const int firstSlot = std::clamp(dlg.selectedBatches().first().startSlot, 0, 15);
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(targetUser);
                lcdPanel_->setStyleStateText(QStringLiteral("%1 [Draft]").arg(firstName));
                if (auto* kbd = lcdPanel_->kbdSetView()) {
                    kbd->setBankAndMeterText(
                        QStringLiteral("U%1 - %2").arg(targetUser + 1).arg(cats.value(firstSlot)),
                        QStringLiteral("4/4"));
                }
            }
        });
    }

    if (auto* sb = lcdPanel_->soundBrowser()) {
                        refreshSoundBrowserBank(sb->currentCategoryIndex(), sb->currentBankIndex());
                    }
                    refreshPackList();
                }, Qt::QueuedConnection);
            });
        });

        connect(menuView, &MenuView::importKorgRequested, this, [this, menuView, refreshPackList, refreshSoundBrowserBank](const QString& filePath, int targetUser) {
            if (!libraryController_) return;
            if (libraryController_->importKorgCatalogToUserBank(filePath.toStdString(), targetUser)) {
                menuView->setImportStatus(QString("Catálogo Korg instalado em U%1").arg(targetUser + 1), "#69f0ae");
                refreshPackList();
                if (auto* stb = lcdPanel_->styleBrowser()) {
        auto refreshStyleBrowser = [this, stb](int catIdx, int bankIdx = -1) {
            const int userIdx = std::clamp(catIdx, 0, 9);
            const int slotIdx = std::clamp(bankIdx >= 0 ? bankIdx : stb->currentBankIndex(), 0, 15);
            stb->setBankNames(core::SetStyleImporter::loadCategoryNames(userIdx));
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(slotIdx + 1));
            QStringList names;
            if (dir.exists()) {
                const QStringList files = dir.entryList(
                    {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                    QDir::Files | QDir::Readable, QDir::Name);
                for (const QString& f : files) {
                    const QString fp = dir.filePath(f);
                    names.append(QStringLiteral("%1 [%2]")
                                     .arg(QFileInfo(f).completeBaseName(),
                                          QStringLiteral("Verified")));
                }
            }
            stb->setItems(names);
            if (names.isEmpty() && lcdPanel_) lcdPanel_->setBpmValue(0);

            // Vazios: desabilita slots (lateral 1..16) e abas (U1..U10) + visual.
            auto dirHasSty = [](const QDir& d) -> bool {
                if (!d.exists()) return false;
                return !d.entryList({QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                                    QDir::Files | QDir::Readable, QDir::Name)
                            .isEmpty();
            };
            const QDir styBase(QStringLiteral("%1/imports/styles").arg(QDir::currentPath()));
            for (int s = 0; s < 16; ++s) {
                const QDir sd(styBase.filePath(
                    QStringLiteral("user_%1/slot_%2").arg(userIdx + 1).arg(s + 1)));
                stb->setBankEnabled(s, dirHasSty(sd));
            }
            for (int u = 0; u < 10; ++u) {
                bool occupied = false;
                for (int s = 0; s < 16 && !occupied; ++s) {
                    const QDir sd(styBase.filePath(
                        QStringLiteral("user_%1/slot_%2").arg(u + 1).arg(s + 1)));
                    occupied = dirHasSty(sd);
                }
                stb->setCategoryEnabled(u, occupied);
            }
        };

        refreshStyleBrowser(0, 0);
        connect(stb, &BrowserView::categorySelected, this, [refreshStyleBrowser, stb](int catIdx) {
            refreshStyleBrowser(catIdx, stb->currentBankIndex());
        });
        connect(stb, &BrowserView::bankSelected, this, [refreshStyleBrowser, stb](int bankIdx) {
            refreshStyleBrowser(stb->currentCategoryIndex(), bankIdx);
        });
        connect(stb, &BrowserView::renameRequested, this, [this, refreshStyleBrowser, stb](int bankIdx, int) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const int slotIdx = std::clamp(bankIdx, 0, 15);
            const QStringList currentNames = core::SetStyleImporter::loadCategoryNames(userIdx);
            bool ok = false;
            const QString newName = QInputDialog::getText(
                this,
                QStringLiteral("Renomear Categoria"),
                QStringLiteral("Nome do Slot %1 em U%2:").arg(slotIdx + 1).arg(userIdx + 1),
                QLineEdit::Normal,
                currentNames.value(slotIdx),
                &ok);
            if (ok && core::SetStyleImporter::saveCategoryName(userIdx, slotIdx, newName)) {
                refreshStyleBrowser(userIdx, slotIdx);
            }
        });
        connect(stb, &BrowserView::itemSelected, this, [this, stb](int, int absSlot) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot >= 0 && absSlot < files.size()) {
                const QString fp = dir.filePath(files[absSlot]);
                const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(userIdx);
                const QString bankLabel = QStringLiteral("U%1 - %2").arg(userIdx + 1).arg(cats.value(std::clamp(stb->currentBankIndex(), 0, 15)));

                int internalIdx = 0;
                QFile mf(fp + QStringLiteral(".meta.json"));
                if (mf.open(QIODevice::ReadOnly)) {
                    internalIdx = QJsonDocument::fromJson(mf.readAll()).object().value(QStringLiteral("internalIndex")).toInt(0);
                }
                loadKorgStyleFile(fp, internalIdx);

                lcdPanel_->setStyleStateText(
                    baseName);
                if (auto* kbd = lcdPanel_->kbdSetView()) {
                    kbd->setBankAndMeterText(bankLabel, QStringLiteral("4/4"));
                    kbd->setClockProgress(1, korgStylePlayer_->totalBars(), 1, QStringLiteral("A"));
                }
            }
        });
        connect(stb, &BrowserView::deleteRequested, this, [refreshStyleBrowser, stb](int, int absSlot) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot >= 0 && absSlot < files.size()) {
                QFile::remove(dir.filePath(files[absSlot]));
                refreshStyleBrowser(userIdx);
            }
        });


        connect(stb, &BrowserView::importSetRequested, this, [this, stb, refreshStyleBrowser]() {
            const QString setDir = QFileDialog::getExistingDirectory(
                this, QStringLiteral("Selecionar pasta .SET"));
            if (setDir.isEmpty()) return;

            const auto banks = core::SetStyleImporter::scanSetDirectory(setDir);
            if (banks.isEmpty()) {
                QMessageBox::warning(this, QStringLiteral("Importar .SET"),
                                     QStringLiteral("Nenhum arquivo .STY encontrado nesta pasta .SET."));
                return;
            }

            const int initialUser = std::clamp(stb->currentCategoryIndex(), 0, 9);
            SetStyleImportDialog dlg(QFileInfo(setDir).fileName(), initialUser, banks, this);
            if (dlg.exec() != QDialog::Accepted || dlg.selectedStyles().isEmpty()) {
                return;
            }

            const int targetUser = std::clamp(dlg.selectedUserIndex(), 0, 9);
            int totalImported = 0;
            int conflictPolicy = 0; // 0=Ask, 1=YesToAll, 2=NoToAll, 3=CancelAll
            for (const auto& batch : dlg.selectedBatches()) {
                if (conflictPolicy == 3) break;
                const int startSlot = std::clamp(batch.startSlot, 0, 15);
                const auto imported = core::SetStyleImporter::importSelectedStyles(
                    batch.styles, targetUser, QString(), startSlot,
                    [this, &conflictPolicy](int slotIdx, const QString& existingFile) {
                        if (conflictPolicy == 1) return core::SlotConflictAction::Overwrite;
                        if (conflictPolicy == 2) return core::SlotConflictAction::Skip;
                        if (conflictPolicy == 3) return core::SlotConflictAction::Cancel;

                        QMessageBox box(this);
                        box.setWindowTitle(QStringLiteral("Slot já ocupado"));
                        box.setText(QStringLiteral("Slot %1 já tem %2. Sobrescrever?")
                                        .arg(slotIdx + 1)
                                        .arg(QFileInfo(existingFile).completeBaseName()));
                        box.setIcon(QMessageBox::Question);
                        box.setStandardButtons(
                            QMessageBox::Yes | QMessageBox::YesToAll |
                            QMessageBox::No | QMessageBox::NoToAll |
                            QMessageBox::Cancel);
                        box.setStyleSheet(QStringLiteral(
                            "QMessageBox { background-color: #1c2026; color: #e6e8ec; }"
                            "QLabel { color: #e6e8ec; }"
                            "QPushButton { background-color: #2e333d; color: #e6e8ec; border: 1px solid #3e4552; border-radius: 4px; padding: 5px 12px; }"));
                        const int res = box.exec();
                        if (res == QMessageBox::Yes) return core::SlotConflictAction::Overwrite;
                        if (res == QMessageBox::YesToAll) {
                            conflictPolicy = 1;
                            return core::SlotConflictAction::Overwrite;
                        }
                        if (res == QMessageBox::No) return core::SlotConflictAction::Skip;
                        if (res == QMessageBox::NoToAll) {
                            conflictPolicy = 2;
                            return core::SlotConflictAction::Skip;
                        }
                        conflictPolicy = 3;
                        return core::SlotConflictAction::Cancel;
                    });
                totalImported += imported.size();
            }
            refreshStyleBrowser(targetUser);
            if (!dlg.selectedBatches().isEmpty() && !dlg.selectedBatches().first().styles.isEmpty()) {
                const QString firstName = dlg.selectedBatches().first().styles.first().styleName;
                const int firstSlot = std::clamp(dlg.selectedBatches().first().startSlot, 0, 15);
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(targetUser);
                lcdPanel_->setStyleStateText(QStringLiteral("%1 [Draft]").arg(firstName));
                if (auto* kbd = lcdPanel_->kbdSetView()) {
                    kbd->setBankAndMeterText(
                        QStringLiteral("U%1 - %2").arg(targetUser + 1).arg(cats.value(firstSlot)),
                        QStringLiteral("4/4"));
                }
            }
        });
    }

    if (auto* sb = lcdPanel_->soundBrowser()) {
                    refreshSoundBrowserBank(sb->currentCategoryIndex(), sb->currentBankIndex());
                }
            } else {
                menuView->setImportStatus("Falha ao importar catálogo Korg (.ins/.csv).", "#ef5350");
            }
        });

        connect(menuView, &MenuView::removeLibraryRequested, this, [this, refreshPackList](const QString& libraryId) {
            if (libraryController_ && libraryController_->removeLibrary(libraryId.toStdString())) {
                refreshPackList();
            }
        });

        connect(menuView, &MenuView::moveLibraryPriorityRequested, this, [this, refreshPackList](const QString& libraryId, int delta) {
            if (libraryController_ && libraryController_->moveLibraryPriority(libraryId.toStdString(), delta)) {
                refreshPackList();
            }
        });
        refreshPackList();

        if (hasSavedCatalog) {
            menuView->setLoadingState(true, "Bibliotecas salvas...");
            auto* loadThread = QThread::create([this, menuView, refreshPackList, refreshSoundBrowserBank]() {
                libraryController_->loadState();
                QMetaObject::invokeMethod(this, [this, menuView, refreshPackList, refreshSoundBrowserBank]() {
                    menuView->setLoadingState(false);
                    refreshPackList();
                    if (auto* stb = lcdPanel_->styleBrowser()) {
        auto refreshStyleBrowser = [this, stb](int catIdx, int bankIdx = -1) {
            const int userIdx = std::clamp(catIdx, 0, 9);
            const int slotIdx = std::clamp(bankIdx >= 0 ? bankIdx : stb->currentBankIndex(), 0, 15);
            stb->setBankNames(core::SetStyleImporter::loadCategoryNames(userIdx));
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(slotIdx + 1));
            QStringList names;
            if (dir.exists()) {
                const QStringList files = dir.entryList(
                    {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                    QDir::Files | QDir::Readable, QDir::Name);
                for (const QString& f : files) {
                    const QString fp = dir.filePath(f);
                    names.append(QStringLiteral("%1 [%2]")
                                     .arg(QFileInfo(f).completeBaseName(),
                                          QStringLiteral("Verified")));
                }
            }
            stb->setItems(names);
            if (names.isEmpty() && lcdPanel_) lcdPanel_->setBpmValue(0);

            // Vazios: desabilita slots (lateral 1..16) e abas (U1..U10) + visual.
            auto dirHasSty = [](const QDir& d) -> bool {
                if (!d.exists()) return false;
                return !d.entryList({QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                                    QDir::Files | QDir::Readable, QDir::Name)
                            .isEmpty();
            };
            const QDir styBase(QStringLiteral("%1/imports/styles").arg(QDir::currentPath()));
            for (int s = 0; s < 16; ++s) {
                const QDir sd(styBase.filePath(
                    QStringLiteral("user_%1/slot_%2").arg(userIdx + 1).arg(s + 1)));
                stb->setBankEnabled(s, dirHasSty(sd));
            }
            for (int u = 0; u < 10; ++u) {
                bool occupied = false;
                for (int s = 0; s < 16 && !occupied; ++s) {
                    const QDir sd(styBase.filePath(
                        QStringLiteral("user_%1/slot_%2").arg(u + 1).arg(s + 1)));
                    occupied = dirHasSty(sd);
                }
                stb->setCategoryEnabled(u, occupied);
            }
        };

        refreshStyleBrowser(0, 0);
        connect(stb, &BrowserView::categorySelected, this, [refreshStyleBrowser, stb](int catIdx) {
            refreshStyleBrowser(catIdx, stb->currentBankIndex());
        });
        connect(stb, &BrowserView::bankSelected, this, [refreshStyleBrowser, stb](int bankIdx) {
            refreshStyleBrowser(stb->currentCategoryIndex(), bankIdx);
        });
        connect(stb, &BrowserView::renameRequested, this, [this, refreshStyleBrowser, stb](int bankIdx, int) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const int slotIdx = std::clamp(bankIdx, 0, 15);
            const QStringList currentNames = core::SetStyleImporter::loadCategoryNames(userIdx);
            bool ok = false;
            const QString newName = QInputDialog::getText(
                this,
                QStringLiteral("Renomear Categoria"),
                QStringLiteral("Nome do Slot %1 em U%2:").arg(slotIdx + 1).arg(userIdx + 1),
                QLineEdit::Normal,
                currentNames.value(slotIdx),
                &ok);
            if (ok && core::SetStyleImporter::saveCategoryName(userIdx, slotIdx, newName)) {
                refreshStyleBrowser(userIdx, slotIdx);
            }
        });
        connect(stb, &BrowserView::itemSelected, this, [this, stb](int, int absSlot) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot >= 0 && absSlot < files.size()) {
                const QString fp = dir.filePath(files[absSlot]);
                const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(userIdx);
                const QString bankLabel = QStringLiteral("U%1 - %2").arg(userIdx + 1).arg(cats.value(std::clamp(stb->currentBankIndex(), 0, 15)));

                int internalIdx = 0;
                QFile mf(fp + QStringLiteral(".meta.json"));
                if (mf.open(QIODevice::ReadOnly)) {
                    internalIdx = QJsonDocument::fromJson(mf.readAll()).object().value(QStringLiteral("internalIndex")).toInt(0);
                }
                loadKorgStyleFile(fp, internalIdx);

                lcdPanel_->setStyleStateText(
                    baseName);
                if (auto* kbd = lcdPanel_->kbdSetView()) {
                    kbd->setBankAndMeterText(bankLabel, QStringLiteral("4/4"));
                    kbd->setClockProgress(1, korgStylePlayer_->totalBars(), 1, QStringLiteral("A"));
                }
            }
        });
        connect(stb, &BrowserView::deleteRequested, this, [refreshStyleBrowser, stb](int, int absSlot) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot >= 0 && absSlot < files.size()) {
                QFile::remove(dir.filePath(files[absSlot]));
                refreshStyleBrowser(userIdx);
            }
        });


        connect(stb, &BrowserView::importSetRequested, this, [this, stb, refreshStyleBrowser]() {
            const QString setDir = QFileDialog::getExistingDirectory(
                this, QStringLiteral("Selecionar pasta .SET"));
            if (setDir.isEmpty()) return;

            const auto banks = core::SetStyleImporter::scanSetDirectory(setDir);
            if (banks.isEmpty()) {
                QMessageBox::warning(this, QStringLiteral("Importar .SET"),
                                     QStringLiteral("Nenhum arquivo .STY encontrado nesta pasta .SET."));
                return;
            }

            const int initialUser = std::clamp(stb->currentCategoryIndex(), 0, 9);
            SetStyleImportDialog dlg(QFileInfo(setDir).fileName(), initialUser, banks, this);
            if (dlg.exec() != QDialog::Accepted || dlg.selectedStyles().isEmpty()) {
                return;
            }

            const int targetUser = std::clamp(dlg.selectedUserIndex(), 0, 9);
            int totalImported = 0;
            int conflictPolicy = 0; // 0=Ask, 1=YesToAll, 2=NoToAll, 3=CancelAll
            for (const auto& batch : dlg.selectedBatches()) {
                if (conflictPolicy == 3) break;
                const int startSlot = std::clamp(batch.startSlot, 0, 15);
                const auto imported = core::SetStyleImporter::importSelectedStyles(
                    batch.styles, targetUser, QString(), startSlot,
                    [this, &conflictPolicy](int slotIdx, const QString& existingFile) {
                        if (conflictPolicy == 1) return core::SlotConflictAction::Overwrite;
                        if (conflictPolicy == 2) return core::SlotConflictAction::Skip;
                        if (conflictPolicy == 3) return core::SlotConflictAction::Cancel;

                        QMessageBox box(this);
                        box.setWindowTitle(QStringLiteral("Slot já ocupado"));
                        box.setText(QStringLiteral("Slot %1 já tem %2. Sobrescrever?")
                                        .arg(slotIdx + 1)
                                        .arg(QFileInfo(existingFile).completeBaseName()));
                        box.setIcon(QMessageBox::Question);
                        box.setStandardButtons(
                            QMessageBox::Yes | QMessageBox::YesToAll |
                            QMessageBox::No | QMessageBox::NoToAll |
                            QMessageBox::Cancel);
                        box.setStyleSheet(QStringLiteral(
                            "QMessageBox { background-color: #1c2026; color: #e6e8ec; }"
                            "QLabel { color: #e6e8ec; }"
                            "QPushButton { background-color: #2e333d; color: #e6e8ec; border: 1px solid #3e4552; border-radius: 4px; padding: 5px 12px; }"));
                        const int res = box.exec();
                        if (res == QMessageBox::Yes) return core::SlotConflictAction::Overwrite;
                        if (res == QMessageBox::YesToAll) {
                            conflictPolicy = 1;
                            return core::SlotConflictAction::Overwrite;
                        }
                        if (res == QMessageBox::No) return core::SlotConflictAction::Skip;
                        if (res == QMessageBox::NoToAll) {
                            conflictPolicy = 2;
                            return core::SlotConflictAction::Skip;
                        }
                        conflictPolicy = 3;
                        return core::SlotConflictAction::Cancel;
                    });
                totalImported += imported.size();
            }
            refreshStyleBrowser(targetUser);
            if (!dlg.selectedBatches().isEmpty() && !dlg.selectedBatches().first().styles.isEmpty()) {
                const QString firstName = dlg.selectedBatches().first().styles.first().styleName;
                const int firstSlot = std::clamp(dlg.selectedBatches().first().startSlot, 0, 15);
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(targetUser);
                lcdPanel_->setStyleStateText(QStringLiteral("%1 [Draft]").arg(firstName));
                if (auto* kbd = lcdPanel_->kbdSetView()) {
                    kbd->setBankAndMeterText(
                        QStringLiteral("U%1 - %2").arg(targetUser + 1).arg(cats.value(firstSlot)),
                        QStringLiteral("4/4"));
                }
            }
        });
    }

    if (auto* sb = lcdPanel_->soundBrowser()) {
                        refreshSoundBrowserBank(sb->currentCategoryIndex(), sb->currentBankIndex());
                    }
                }, Qt::QueuedConnection);
            });
            connect(loadThread, &QThread::finished, loadThread, &QObject::deleteLater);
            loadThread->start();
        }
    }

    if (auto* stb = lcdPanel_->styleBrowser()) {
        auto refreshStyleBrowser = [this, stb](int catIdx, int bankIdx = -1) {
            const int userIdx = std::clamp(catIdx, 0, 9);
            const int slotIdx = std::clamp(bankIdx >= 0 ? bankIdx : stb->currentBankIndex(), 0, 15);
            stb->setBankNames(core::SetStyleImporter::loadCategoryNames(userIdx));
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(slotIdx + 1));
            QStringList names;
            if (dir.exists()) {
                const QStringList files = dir.entryList(
                    {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                    QDir::Files | QDir::Readable, QDir::Name);
                for (const QString& f : files) {
                    const QString fp = dir.filePath(f);
                    names.append(QStringLiteral("%1 [%2]")
                                     .arg(QFileInfo(f).completeBaseName(),
                                          QStringLiteral("Verified")));
                }
            }
            stb->setItems(names);
            if (names.isEmpty() && lcdPanel_) lcdPanel_->setBpmValue(0);

            // Vazios: desabilita slots (lateral 1..16) e abas (U1..U10) + visual.
            auto dirHasSty = [](const QDir& d) -> bool {
                if (!d.exists()) return false;
                return !d.entryList({QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                                    QDir::Files | QDir::Readable, QDir::Name)
                            .isEmpty();
            };
            const QDir styBase(QStringLiteral("%1/imports/styles").arg(QDir::currentPath()));
            for (int s = 0; s < 16; ++s) {
                const QDir sd(styBase.filePath(
                    QStringLiteral("user_%1/slot_%2").arg(userIdx + 1).arg(s + 1)));
                stb->setBankEnabled(s, dirHasSty(sd));
            }
            for (int u = 0; u < 10; ++u) {
                bool occupied = false;
                for (int s = 0; s < 16 && !occupied; ++s) {
                    const QDir sd(styBase.filePath(
                        QStringLiteral("user_%1/slot_%2").arg(u + 1).arg(s + 1)));
                    occupied = dirHasSty(sd);
                }
                stb->setCategoryEnabled(u, occupied);
            }
        };

        refreshStyleBrowser(0, 0);
        connect(stb, &BrowserView::categorySelected, this, [refreshStyleBrowser, stb](int catIdx) {
            refreshStyleBrowser(catIdx, stb->currentBankIndex());
        });
        connect(stb, &BrowserView::bankSelected, this, [refreshStyleBrowser, stb](int bankIdx) {
            refreshStyleBrowser(stb->currentCategoryIndex(), bankIdx);
        });
        connect(stb, &BrowserView::renameRequested, this, [this, refreshStyleBrowser, stb](int bankIdx, int) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const int slotIdx = std::clamp(bankIdx, 0, 15);
            const QStringList currentNames = core::SetStyleImporter::loadCategoryNames(userIdx);
            bool ok = false;
            const QString newName = QInputDialog::getText(
                this,
                QStringLiteral("Renomear Categoria"),
                QStringLiteral("Nome do Slot %1 em U%2:").arg(slotIdx + 1).arg(userIdx + 1),
                QLineEdit::Normal,
                currentNames.value(slotIdx),
                &ok);
            if (ok && core::SetStyleImporter::saveCategoryName(userIdx, slotIdx, newName)) {
                refreshStyleBrowser(userIdx, slotIdx);
            }
        });
        connect(stb, &BrowserView::itemSelected, this, [this, stb](int, int absSlot) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot >= 0 && absSlot < files.size()) {
                const QString fp = dir.filePath(files[absSlot]);
                const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(userIdx);
                const QString bankLabel = QStringLiteral("U%1 - %2").arg(userIdx + 1).arg(cats.value(std::clamp(stb->currentBankIndex(), 0, 15)));

                int internalIdx = 0;
                QFile mf(fp + QStringLiteral(".meta.json"));
                if (mf.open(QIODevice::ReadOnly)) {
                    internalIdx = QJsonDocument::fromJson(mf.readAll()).object().value(QStringLiteral("internalIndex")).toInt(0);
                }
                loadKorgStyleFile(fp, internalIdx);

                lcdPanel_->setStyleStateText(
                    baseName);
                if (auto* kbd = lcdPanel_->kbdSetView()) {
                    kbd->setBankAndMeterText(bankLabel, QStringLiteral("4/4"));
                    kbd->setClockProgress(1, korgStylePlayer_->totalBars(), 1, QStringLiteral("A"));
                }
            }
        });
        connect(stb, &BrowserView::deleteRequested, this, [refreshStyleBrowser, stb](int, int absSlot) {
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot >= 0 && absSlot < files.size()) {
                QFile::remove(dir.filePath(files[absSlot]));
                refreshStyleBrowser(userIdx);
            }
        });


        connect(stb, &BrowserView::importSetRequested, this, [this, stb, refreshStyleBrowser]() {
            const QString setDir = QFileDialog::getExistingDirectory(
                this, QStringLiteral("Selecionar pasta .SET"));
            if (setDir.isEmpty()) return;

            const auto banks = core::SetStyleImporter::scanSetDirectory(setDir);
            if (banks.isEmpty()) {
                QMessageBox::warning(this, QStringLiteral("Importar .SET"),
                                     QStringLiteral("Nenhum arquivo .STY encontrado nesta pasta .SET."));
                return;
            }

            const int initialUser = std::clamp(stb->currentCategoryIndex(), 0, 9);
            SetStyleImportDialog dlg(QFileInfo(setDir).fileName(), initialUser, banks, this);
            if (dlg.exec() != QDialog::Accepted || dlg.selectedStyles().isEmpty()) {
                return;
            }

            const int targetUser = std::clamp(dlg.selectedUserIndex(), 0, 9);
            int totalImported = 0;
            int conflictPolicy = 0; // 0=Ask, 1=YesToAll, 2=NoToAll, 3=CancelAll
            for (const auto& batch : dlg.selectedBatches()) {
                if (conflictPolicy == 3) break;
                const int startSlot = std::clamp(batch.startSlot, 0, 15);
                const auto imported = core::SetStyleImporter::importSelectedStyles(
                    batch.styles, targetUser, QString(), startSlot,
                    [this, &conflictPolicy](int slotIdx, const QString& existingFile) {
                        if (conflictPolicy == 1) return core::SlotConflictAction::Overwrite;
                        if (conflictPolicy == 2) return core::SlotConflictAction::Skip;
                        if (conflictPolicy == 3) return core::SlotConflictAction::Cancel;

                        QMessageBox box(this);
                        box.setWindowTitle(QStringLiteral("Slot já ocupado"));
                        box.setText(QStringLiteral("Slot %1 já tem %2. Sobrescrever?")
                                        .arg(slotIdx + 1)
                                        .arg(QFileInfo(existingFile).completeBaseName()));
                        box.setIcon(QMessageBox::Question);
                        box.setStandardButtons(
                            QMessageBox::Yes | QMessageBox::YesToAll |
                            QMessageBox::No | QMessageBox::NoToAll |
                            QMessageBox::Cancel);
                        box.setStyleSheet(QStringLiteral(
                            "QMessageBox { background-color: #1c2026; color: #e6e8ec; }"
                            "QLabel { color: #e6e8ec; }"
                            "QPushButton { background-color: #2e333d; color: #e6e8ec; border: 1px solid #3e4552; border-radius: 4px; padding: 5px 12px; }"));
                        const int res = box.exec();
                        if (res == QMessageBox::Yes) return core::SlotConflictAction::Overwrite;
                        if (res == QMessageBox::YesToAll) {
                            conflictPolicy = 1;
                            return core::SlotConflictAction::Overwrite;
                        }
                        if (res == QMessageBox::No) return core::SlotConflictAction::Skip;
                        if (res == QMessageBox::NoToAll) {
                            conflictPolicy = 2;
                            return core::SlotConflictAction::Skip;
                        }
                        conflictPolicy = 3;
                        return core::SlotConflictAction::Cancel;
                    });
                totalImported += imported.size();
            }
            refreshStyleBrowser(targetUser);
            if (!dlg.selectedBatches().isEmpty() && !dlg.selectedBatches().first().styles.isEmpty()) {
                const QString firstName = dlg.selectedBatches().first().styles.first().styleName;
                const int firstSlot = std::clamp(dlg.selectedBatches().first().startSlot, 0, 15);
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(targetUser);
                lcdPanel_->setStyleStateText(QStringLiteral("%1 [Draft]").arg(firstName));
                if (auto* kbd = lcdPanel_->kbdSetView()) {
                    kbd->setBankAndMeterText(
                        QStringLiteral("U%1 - %2").arg(targetUser + 1).arg(cats.value(firstSlot)),
                        QStringLiteral("4/4"));
                }
            }
        });
    }

    if (auto* sb = lcdPanel_->soundBrowser()) {
        refreshSoundBrowserBank(sb->currentCategoryIndex(), sb->currentBankIndex());
        connect(sb, &BrowserView::categorySelected, this, [sb, refreshSoundBrowserBank](int userIdx) {
            refreshSoundBrowserBank(userIdx, sb->currentBankIndex());
        });
        connect(sb, &BrowserView::bankSelected, this, [sb, refreshSoundBrowserBank](int familyIdx) {
            refreshSoundBrowserBank(sb->currentCategoryIndex(), familyIdx);
        });
        connect(sb, &BrowserView::itemSelected, this, [this, sb, mixerPanel, activeBrowserChannel, activeBrowserIsVoice](int familyIdx, int absSlotIdx) {
            if (!libraryController_ || absSlotIdx < 0) return;
            const auto slotEntries = libraryController_->getSlotList(sb->currentCategoryIndex(), familyIdx);
            if (static_cast<std::size_t>(absSlotIdx) < slotEntries.size()) {
                const auto& entry = slotEntries[static_cast<std::size_t>(absSlotIdx)];
                const auto opMode = midiOutput_ ? midiOutput_->operationMode() : midi::OperationMode::LiveShow;
                if (!entry.isHardwareKorg &&
                    opMode == midi::OperationMode::LiveShow &&
                    entry.trustStatus != midi::MappingTrustStatus::Verified) {
                    lcdPanel_->setStyleStateText(
                        QStringLiteral("Bloqueado em LiveShow: %1 (Draft)").arg(QString::fromStdString(entry.name)));
                    return;
                }
                const int targetCh = *activeBrowserChannel;
                const bool isVoice = *activeBrowserIsVoice;
                if (entry.isHardwareKorg) {
                    if (korgRouter_) {
                        korgRouter_->sendBankAndProgram(targetCh, entry.address.msb, entry.address.lsb, entry.address.program);
                    }
                } else {
                    libraryController_->selectSlot(sb->currentCategoryIndex(), familyIdx, absSlotIdx);
                }
                const QString name = QString::fromStdString(entry.name);
                if (isVoice && targetCh >= 0 && targetCh < 4) {
                    VoiceIdentity& vi = voiceIdentity_[static_cast<std::size_t>(targetCh)];
                    vi.valid = true;
                    vi.name = name;
                    vi.msb = entry.address.msb;
                    vi.lsb = entry.address.lsb;
                    vi.program = entry.address.program;
                    vi.kind = entry.isHardwareKorg ? 1 : 2;
                    mixerPanel->setVoiceInstrument(targetCh, name);
                    if (auto* kbd = lcdPanel_->kbdSetView()) {
                        kbd->setSoundPartName(targetCh, name);
                    }
                } else if (!isVoice && targetCh >= 0 && targetCh < 16) {
                    mixerPanel->setMidiChannelInstrument(targetCh, name);
                }
                return;
            }
            libraryController_->selectSlot(sb->currentCategoryIndex(), familyIdx, absSlotIdx);
        });

        connect(sb, &BrowserView::renameRequested, this, [this, sb, refreshSoundBrowserBank](int familyIdx, int absSlotIdx) {
            if (!libraryController_ || absSlotIdx < 0) return;
            const int userIdx = sb->currentCategoryIndex();
            const auto slotEntries = libraryController_->getSlotList(userIdx, familyIdx);
            if (static_cast<std::size_t>(absSlotIdx) >= slotEntries.size()) return;
            bool ok = false;
            const QString curName = QString::fromStdString(slotEntries[static_cast<std::size_t>(absSlotIdx)].name);
            const QString newName = QInputDialog::getText(this, "Renomear Timbre", "Novo nome:", QLineEdit::Normal, curName, &ok);
            if (ok && !newName.trimmed().isEmpty()) {
                if (libraryController_->renameSlot(userIdx, familyIdx, absSlotIdx, newName.trimmed().toStdString())) {
                    refreshSoundBrowserBank(userIdx, familyIdx);
                }
            }
        });
        connect(sb, &BrowserView::deleteRequested, this, [this, sb, refreshSoundBrowserBank](int familyIdx, int absSlotIdx) {
            if (!libraryController_ || absSlotIdx < 0) return;
            const int userIdx = sb->currentCategoryIndex();
            if (libraryController_->removeSlot(userIdx, familyIdx, absSlotIdx)) {
                refreshSoundBrowserBank(userIdx, familyIdx);
            }
        });
        connect(sb, &BrowserView::saveRequested, this, [this]() {
            if (libraryController_ && libraryController_->saveState()) {
                QMessageBox::information(this, "Sound Browser", "Bancos U1–U10 salvos com sucesso.");
            }
        });

        auto openPresetPicker = [this, sb, refreshSoundBrowserBank](int familyIdx, int absSlotIdx) {
            if (!libraryController_ || absSlotIdx < 0) return;
            const auto packs = libraryController_->listLoadedPacks();
            if (packs.empty()) return;

            PresetPickerDialog dlg(*libraryController_, packs, this);
            if (dlg.exec() == QDialog::Accepted) {
                if (const auto chosen = dlg.selectedPatch()) {
                    const int userIdx = sb->currentCategoryIndex();
                    libraryController_->assignSlot(userIdx, familyIdx, absSlotIdx, *chosen);
                    refreshSoundBrowserBank(userIdx, familyIdx);
                }
            }
        };

        connect(sb, &BrowserView::createRequested, this, openPresetPicker);
        connect(sb, &BrowserView::editRequested, this, openPresetPicker);
    }

    telemetryTimer_ = new QTimer(this);
    connect(telemetryTimer_, &QTimer::timeout, this, &MainWindow::updateTelemetry);
    telemetryTimer_->start(33); // ~30 Hz UI polling
}

MainWindow::~MainWindow() {
    midiThreadStop_.store(true, std::memory_order_relaxed);
    if (midiSchedulerThread_.joinable()) {
        midiSchedulerThread_.join();
    }
    audio_.setSoundSource(nullptr);
    audio_.shutdown();
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    if (view_ && scene_ && view_->viewport()->width() > 0 && view_->viewport()->height() > 0) {
        view_->fitInView(scene_->sceneRect(), Qt::IgnoreAspectRatio);
    }
}

void MainWindow::updateTelemetry() {
    const auto& state = core_.sharedState();
    std::uint32_t bar = state.currentBar.load(std::memory_order_relaxed);
    std::uint32_t beat = state.currentBeat.load(std::memory_order_relaxed);
    std::uint8_t var = state.activeVariation.load(std::memory_order_relaxed);
    int beatsPerBar = 4;
    if (korgStylePlayer_ && korgStyleLoaded_) {
        // Telemetria REAL do motor Korg: compasso/batida/variação andam no LCD.
        const bool playing = korgStylePlayer_->isPlaying();
        bar = playing ? static_cast<std::uint32_t>(std::max(1, korgStylePlayer_->currentBar())) : 1u;
        beat = playing ? static_cast<std::uint32_t>(std::max(1, korgStylePlayer_->currentBeat())) : 1u;
        var = static_cast<std::uint8_t>(std::clamp(korgStylePlayer_->activeVariation(), 0, 3));
        beatsPerBar = std::max(1, korgStylePlayer_->beatsPerBar());
    }
    lcdPanel_->updateTelemetry(
        bar,
        beat,
        var,
        state.lastFrameCount.load(std::memory_order_relaxed),
        state.minFrameCount.load(std::memory_order_relaxed),
        state.maxFrameCount.load(std::memory_order_relaxed),
        state.xrunCount.load(std::memory_order_relaxed),
        beatsPerBar);
}

void MainWindow::setSimulateNoKorg(bool enabled) {
    const bool liveShow =
        (midiOutput_ && midiOutput_->operationMode() == midi::OperationMode::LiveShow);
    simulateNoKorg_ = enabled && !liveShow;
    if (lcdPanel_) {
        lcdPanel_->setSimulationBadge(simulateNoKorg_);
        if (lcdPanel_->menuView()) {
            lcdPanel_->menuView()->setSimulationEnabled(simulateNoKorg_);
        }
    }
    qWarning() << "[SIM] modo simulacao" << (simulateNoKorg_ ? "ON" : "OFF");
}

void MainWindow::syncKorgSectionState() {
    if (!korgStylePlayer_ || !rhythmStrip_) {
        return;
    }
    // Player parou sozinho (ENDING / FADE OUT): desmarca o START/STOP.
    if (auto* sb = rhythmStrip_->startStopButton()) {
        if (sb->isChecked() && !korgStylePlayer_->isPlaying()) {
            sb->blockSignals(true);
            sb->setChecked(false);
            sb->blockSignals(false);
        }
    }
    const int active = static_cast<int>(korgStylePlayer_->activeElement());
    if (active != lastAppliedKorgElement_) {
        lastAppliedKorgElement_ = active;
        rhythmStrip_->setActiveElement(active);
        rhythmStrip_->setPendingElement(-1); // virada aplicada: para o pisca
        korgPendingElement_ = -1;
        korgPendingTicks_ = 0;
        return;
    }
    // One-shot curto (troca ida/volta) que o poll nao observou, ou virada que
    // nao veio: cancela o pisca por timeout (~3 s) para nao ficar preso.
    if (korgPendingElement_ >= 0) {
        if (++korgPendingTicks_ > 40) {
            rhythmStrip_->setPendingElement(-1);
            korgPendingElement_ = -1;
            korgPendingTicks_ = 0;
        }
    }
}

void MainWindow::setOperationMode(midi::OperationMode next) {
    if (midiOutput_) {
        midiOutput_->setOperationMode(next);
    }
    if (libraryController_) {
        libraryController_->setOperationMode(next);
    }
    if (lcdPanel_) {
        lcdPanel_->setOperationModeBadge(next);
        // LiveShow trava o Modo Simulacao (desligado/disabled).
        if (lcdPanel_->menuView()) {
            const bool live = (next == midi::OperationMode::LiveShow);
            lcdPanel_->menuView()->setSimulationLocked(live);
            if (live) {
                simulateNoKorg_ = false;
                lcdPanel_->setSimulationBadge(false);
            }
        }
    }
}

int MainWindow::activeKorgElement() const {
    return korgStylePlayer_ ? static_cast<int>(korgStylePlayer_->activeElement()) : -1;
}

bool MainWindow::korgPlaying() const {
    return korgStylePlayer_ && korgStylePlayer_->isPlaying();
}

void MainWindow::refreshKorgMixerMutes() {
    if (!korgStylePlayer_) {
        return;
    }
    bool anySolo = false;
    for (int ch = 8; ch <= 15; ++ch) {
        if (midiMixSolo_[static_cast<std::size_t>(ch)]) {
            anySolo = true;
            break;
        }
    }
    for (int ch = 8; ch <= 15; ++ch) {
        const bool muted = anySolo ? !midiMixSolo_[static_cast<std::size_t>(ch)]
                                   : midiMixMute_[static_cast<std::size_t>(ch)];
        korgStylePlayer_->setTrackMuteByChannel(ch, muted);
    }
}

MainWindow::KorgMemorySnapshot MainWindow::captureKorgSnapshot() const {
    KorgMemorySnapshot s;
    s.valid = true;
    s.bpm = lcdPanel_ ? lcdPanel_->bpmValue() : 0;
    s.variation = korgStylePlayer_ ? korgStylePlayer_->activeVariation() : 0;
    for (int ch = 0; ch < 16; ++ch) {
        s.volumes[static_cast<std::size_t>(ch)] =
            mixerPanel_ ? mixerPanel_->midiChannelVolume(ch) : 100;
    }
    s.mute = midiMixMute_;
    s.solo = midiMixSolo_;
    s.bassInv = korgStylePlayer_ ? korgStylePlayer_->bassInversion() : false;
    s.manualBass = korgStylePlayer_ ? korgStylePlayer_->manualBassEnabled() : false;
    s.syncStop = syncStopEnabled_;
    s.tempoLock = tempoLocked_;
    s.autoFill = rhythmStrip_ && rhythmStrip_->autoFillEnabled();
    // Fase 9: o ritmo (STY) e as vozes UP1..3 + LOWER tambem vao para o slot.
    s.stylePath = currentStylePath_;
    s.styleIndex = currentStyleIndex_;
    for (int i = 0; i < 4; ++i) {
        KorgMemorySnapshot::VoiceSlot& v = s.voices[static_cast<std::size_t>(i)];
        const VoiceIdentity& vi = voiceIdentity_[static_cast<std::size_t>(i)];
        v.valid = vi.valid;
        v.kind = vi.kind;
        v.msb = vi.msb;
        v.lsb = vi.lsb;
        v.program = vi.program;
        v.name = vi.name;
        v.volume = korgRouter_ ? korgRouter_->voiceVolume(i) : 100;
        v.mute = korgRouter_ ? korgRouter_->voiceMuted(i) : false;
        v.solo = korgRouter_ ? korgRouter_->voiceSoloed(i) : false;
        v.octave = korgRouter_ ? korgRouter_->voiceOctave(i) : 0;
    }
    return s;
}

void MainWindow::applyKorgSnapshot(const KorgMemorySnapshot& s, bool onlyVoices) {
    if (!onlyVoices) {
        // Fase 9: FREEZE OFF -> recall completo, incluindo o RITMO (STY) do slot.
        if (!s.stylePath.isEmpty() && QFile::exists(s.stylePath) &&
            (s.stylePath != currentStylePath_ || s.styleIndex != currentStyleIndex_)) {
            (void)loadKorgStyleFile(s.stylePath, s.styleIndex);
        }
        if (lcdPanel_) {
            lcdPanel_->setBpmValue(s.bpm);
            emit lcdPanel_->bpmChanged(s.bpm);
        }
        if (mixerPanel_) {
            for (int ch = 0; ch < 16; ++ch) {
                mixerPanel_->setMidiChannelVolume(ch, s.volumes[static_cast<std::size_t>(ch)]);
            }
            for (int ch = 8; ch <= 15; ++ch) {
                mixerPanel_->setMidiChannelMute(ch, s.mute[static_cast<std::size_t>(ch)]);
                mixerPanel_->setMidiChannelSolo(ch, s.solo[static_cast<std::size_t>(ch)]);
                if (korgStylePlayer_) {
                    korgStylePlayer_->setTrackVolumeByChannel(
                        ch, s.volumes[static_cast<std::size_t>(ch)]);
                }
            }
            midiMixMute_ = s.mute;
            midiMixSolo_ = s.solo;
            refreshKorgMixerMutes();
        }
        syncStopEnabled_ = s.syncStop;
        tempoLocked_ = s.tempoLock;
        if (auto* ob = rhythmStrip_ ? rhythmStrip_->syncStopButton() : nullptr) {
            ob->setChecked(s.syncStop);
        }
        if (auto* ob = padsAuxPanel_ ? padsAuxPanel_->bassInvButton() : nullptr) {
            ob->setChecked(s.bassInv);
        }
        if (auto* ob = padsAuxPanel_ ? padsAuxPanel_->manualBassButton() : nullptr) {
            ob->setChecked(s.manualBass);
        }
        if (auto* ob = padsAuxPanel_ ? padsAuxPanel_->tempoLockButton() : nullptr) {
            ob->setChecked(s.tempoLock);
        }
        if (rhythmStrip_ && rhythmStrip_->autoFillButton()) {
            rhythmStrip_->autoFillButton()->setChecked(s.autoFill);
        }
        if (korgStylePlayer_) {
            const int v = std::clamp(s.variation, 0, 3);
            const auto varId = static_cast<core::KorgStyleElementId>(v);
            if (korgStylePlayer_->isPlaying()) {
                korgStylePlayer_->setActiveElement(varId);
            } else {
                korgStylePlayer_->setActiveElementImmediate(varId);
                if (rhythmStrip_) rhythmStrip_->setActiveElement(v);
            }
        }
    }
    // Fase 9: grupo VOICE (UP1^3 + LOWER) e sempre aplicado (FREEZE ON = so vozes).
    applyVoicesFromSnapshot(s);
}

void MainWindow::applyVoicesFromSnapshot(const KorgMemorySnapshot& s) {
    for (int i = 0; i < 4; ++i) {
        const KorgMemorySnapshot::VoiceSlot& v = s.voices[static_cast<std::size_t>(i)];
        if (!v.valid) continue;
        if (korgRouter_) {
            korgRouter_->setVoiceVolume(i, v.volume);
            korgRouter_->setVoiceMute(i, v.mute);
            korgRouter_->setVoiceSolo(i, v.solo);
            korgRouter_->setVoiceOctave(i, v.octave);
        }
        if (mixerPanel_) {
            mixerPanel_->setVoiceInstrument(i, v.name);
            mixerPanel_->setVoiceVolume(i, v.volume);
            mixerPanel_->setVoiceMute(i, v.mute);
            mixerPanel_->setVoiceSolo(i, v.solo);
        }
        if (lcdPanel_) {
            if (auto* kbd = lcdPanel_->kbdSetView()) {
                kbd->setSoundPartName(i, v.name);
            }
        }
        if (v.kind == 1 && korgRouter_) {
            korgRouter_->sendBankAndProgram(i, v.msb, v.lsb, v.program);
        } else if (v.kind == 2 && libraryController_) {
            core::MidiAddress addr;
            addr.msb = static_cast<std::uint8_t>(v.msb);
            addr.lsb = static_cast<std::uint8_t>(v.lsb);
            addr.program = static_cast<std::uint8_t>(v.program);
            libraryController_->selectPatchOnChannel(i, addr);
        }
        VoiceIdentity& vi = voiceIdentity_[static_cast<std::size_t>(i)];
        vi.valid = true;
        vi.kind = v.kind;
        vi.msb = v.msb;
        vi.lsb = v.lsb;
        vi.program = v.program;
        vi.name = v.name;
    }
}

void MainWindow::handleRegistrationSlot(int slot0To9) {
    if (slot0To9 < 0 || slot0To9 > 9) return;
    if (registrationArmed_) {
        regMemory_[static_cast<std::size_t>(currentRegBank_)][static_cast<std::size_t>(slot0To9)] =
            captureKorgSnapshot();
        saveRegistrations();
        registrationArmed_ = false;
        if (regBar_) {
            regBar_->setMemoryArmed(false);
            regBar_->selectSlot(slot0To9);
        }
        qWarning() << "[REG] slot" << (slot0To9 + 1) << "gravado no banco" << (currentRegBank_ + 1);
        return;
    }
    const KorgMemorySnapshot& s =
        regMemory_[static_cast<std::size_t>(currentRegBank_)][static_cast<std::size_t>(slot0To9)];
    if (!s.valid) {
        qWarning() << "[REG] slot" << (slot0To9 + 1) << "vazio no banco" << (currentRegBank_ + 1);
        return;
    }
    applyKorgSnapshot(s, registrationFreeze_);
    if (regBar_) regBar_->selectSlot(slot0To9);
    qWarning() << "[REG] slot" << (slot0To9 + 1) << "restaurado (freeze=" << registrationFreeze_ << ")";
}

void MainWindow::loadRegistrations() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty()) return;
    QFile f(dir + "/registrations.json");
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    currentRegBank_ = std::clamp(root.value("currentBank").toInt(0), 0, 9);
    const QJsonArray banks = root.value("banks").toArray();
    for (int b = 0; b < 10 && b < banks.size(); ++b) {
        const QJsonArray slotArr = banks.at(b).toObject().value("slots").toArray();
        for (int sl = 0; sl < 10 && sl < slotArr.size(); ++sl) {
            if (!slotArr.at(sl).isObject()) continue;
            const QJsonObject so = slotArr.at(sl).toObject();
            KorgMemorySnapshot sn;
            sn.valid = true;
            sn.bpm = so.value("bpm").toInt(120);
            sn.variation = so.value("variation").toInt(0);
            const QJsonArray vol = so.value("volumes").toArray();
            const QJsonArray mute = so.value("mute").toArray();
            const QJsonArray solo = so.value("solo").toArray();
            for (int ch = 0; ch < 16; ++ch) {
                sn.volumes[static_cast<std::size_t>(ch)] = vol.at(ch).toInt(100);
                sn.mute[static_cast<std::size_t>(ch)] = mute.at(ch).toBool(false);
                sn.solo[static_cast<std::size_t>(ch)] = solo.at(ch).toBool(false);
            }
            sn.bassInv = so.value("bassInv").toBool(false);
            sn.manualBass = so.value("manualBass").toBool(false);
            sn.syncStop = so.value("syncStop").toBool(false);
            sn.tempoLock = so.value("tempoLock").toBool(false);
            sn.autoFill = so.value("autoFill").toBool(false);
            sn.stylePath = so.value("stylePath").toString();
            sn.styleIndex = so.value("styleIndex").toInt(0);
            const QJsonArray voicesArr = so.value("voices").toArray();
            for (int v = 0; v < 4 && v < voicesArr.size(); ++v) {
                if (!voicesArr.at(v).isObject()) continue;
                const QJsonObject vo = voicesArr.at(v).toObject();
                auto& dst = sn.voices[static_cast<std::size_t>(v)];
                dst.valid = vo.value("valid").toBool(true);
                dst.kind = vo.value("kind").toInt(0);
                dst.msb = vo.value("msb").toInt(0);
                dst.lsb = vo.value("lsb").toInt(0);
                dst.program = vo.value("program").toInt(0);
                dst.name = vo.value("name").toString();
                dst.volume = vo.value("volume").toInt(100);
                dst.mute = vo.value("mute").toBool(false);
                dst.solo = vo.value("solo").toBool(false);
                dst.octave = vo.value("octave").toInt(0);
            }
            regMemory_[static_cast<std::size_t>(b)][static_cast<std::size_t>(sl)] = sn;
        }
    }
}

void MainWindow::saveRegistrations() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty()) return;
    QDir().mkpath(dir);
    QJsonObject root;
    root["currentBank"] = currentRegBank_;
    QJsonArray banks;
    for (int b = 0; b < 10; ++b) {
        QJsonObject bo;
        QJsonArray slotArr;
        for (int sl = 0; sl < 10; ++sl) {
            const KorgMemorySnapshot& sn =
                regMemory_[static_cast<std::size_t>(b)][static_cast<std::size_t>(sl)];
            if (!sn.valid) {
                slotArr.append(QJsonValue::Null);
                continue;
            }
            QJsonObject so;
            so["bpm"] = sn.bpm;
            so["variation"] = sn.variation;
            QJsonArray vol, mute, solo;
            for (int ch = 0; ch < 16; ++ch) {
                vol.append(sn.volumes[static_cast<std::size_t>(ch)]);
                mute.append(sn.mute[static_cast<std::size_t>(ch)]);
                solo.append(sn.solo[static_cast<std::size_t>(ch)]);
            }
            so["volumes"] = vol;
            so["mute"] = mute;
            so["solo"] = solo;
            so["bassInv"] = sn.bassInv;
            so["manualBass"] = sn.manualBass;
            so["syncStop"] = sn.syncStop;
            so["tempoLock"] = sn.tempoLock;
            so["autoFill"] = sn.autoFill;
            so["stylePath"] = sn.stylePath;
            so["styleIndex"] = sn.styleIndex;
            QJsonArray voicesArr;
            for (int v = 0; v < 4; ++v) {
                const KorgMemorySnapshot::VoiceSlot& vs = sn.voices[static_cast<std::size_t>(v)];
                QJsonObject vo;
                vo["valid"] = vs.valid;
                vo["kind"] = vs.kind;
                vo["msb"] = vs.msb;
                vo["lsb"] = vs.lsb;
                vo["program"] = vs.program;
                vo["name"] = vs.name;
                vo["volume"] = vs.volume;
                vo["mute"] = vs.mute;
                vo["solo"] = vs.solo;
                vo["octave"] = vs.octave;
                voicesArr.append(vo);
            }
            so["voices"] = voicesArr;
            slotArr.append(so);
        }
        bo["slots"] = slotArr;
        banks.append(bo);
    }
    root["banks"] = banks;
    QFile f(dir + "/registrations.json");
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    }
}

void MainWindow::automationSetVoice(int layer, int msb, int lsb, int program, const QString& name) {
    if (layer < 0 || layer >= 4) return;
    VoiceIdentity& vi = voiceIdentity_[static_cast<std::size_t>(layer)];
    vi.valid = true;
    vi.kind = 1;
    vi.msb = msb;
    vi.lsb = lsb;
    vi.program = program;
    vi.name = name;
    if (korgRouter_) korgRouter_->sendBankAndProgram(layer, msb, lsb, program);
    if (mixerPanel_) mixerPanel_->setVoiceInstrument(layer, name);
    if (lcdPanel_) {
        if (auto* kbd = lcdPanel_->kbdSetView()) kbd->setSoundPartName(layer, name);
    }
}

QString MainWindow::automationVoiceName(int layer) const {
    if (layer < 0 || layer >= 4) return QString();
    return voiceIdentity_[static_cast<std::size_t>(layer)].name;
}

void MainWindow::sendKorgControlProgram(int program, const QString& label) {
    if (simulateNoKorg_ || !midiOutput_ || !midiOutput_->isOpen()) {
        const QString line = QStringLiteral("SIM CTRL PC=%1 (%2) ch=%3")
                                 .arg(program)
                                 .arg(label)
                                 .arg(korgControlChannel_ + 1);
        simulationLog_.append(line);
        if (simulationLog_.size() > 4000) simulationLog_.removeFirst();
        qWarning().noquote() << line;
        return;
    }
    midiOutput_->sendProgramChange(korgControlChannel_, program);
    qWarning().noquote()
        << QStringLiteral("[CTRL] PC=%1 (%2) ch=%3").arg(program).arg(label).arg(korgControlChannel_ + 1);
}

bool MainWindow::loadKorgStyleFile(const QString& styFilePath, int internalIndex) {
    const int bpmBefore = lcdPanel_ ? lcdPanel_->bpmValue() : 0;
    core::KorgStyleBank bank;
    if (!bank.loadFromFile(styFilePath)) {
        return false;
    }
    // Fase 5: guarda o estilo anterior (STYLE CHANGE) e o BPM atual (TEMPO LOCK).
    if (styFilePath != currentStylePath_ || internalIndex != currentStyleIndex_) {
        previousStylePath_ = currentStylePath_;
        previousStyleIndex_ = currentStyleIndex_;
    }
    currentStylePath_ = styFilePath;
    currentStyleIndex_ = internalIndex;
    const auto doc = bank.parseStyleByIndex(internalIndex);
    if (korgStylePlayer_) {
        korgStylePlayer_->setDocument(doc, midi::MappingTrustStatus::Verified);
    }
    if (rhythmStrip_) {
        configureKorgStripForDocument(doc);
        rhythmStrip_->setStyleLoaded(true);
    }
    if (lcdPanel_) {
        // Fase 5 - TEMPO LOCK: com lock ON, mantem o BPM atual ao carregar outro estilo.
        const int targetBpm = tempoLocked_ ? bpmBefore : doc.tempoBpm;
        lcdPanel_->setBpmValue(targetBpm);
        // Nome do ritmo no LCD (nunca sobrescrito por clique de secao).
        lcdPanel_->setStyleStateText(QFileInfo(styFilePath).completeBaseName());
        if (tempoLocked_ && korgStylePlayer_) {
            korgStylePlayer_->setBpm(targetBpm > 0 ? targetBpm : 120);
        }
    }
    if (mixerPanel_) {
        // Nomes das trilhas do estilo nos canais do MIXER MIDI 16 (CH 9..16 = indice 8..15).
        static const int kStyleChIdx[8] = {8, 9, 7, 10, 11, 12, 13, 14}; // Drum,Perc,Bass,Acc1..5
        static const char* kStyleNames[8] = {"Drums", "Perc", "Bass", "Acc1", "Acc2", "Acc3", "Acc4", "Acc5"};
        for (int i = 0; i < 8; ++i) {
            mixerPanel_->setMidiChannelInstrument(kStyleChIdx[i], QString::fromLatin1(kStyleNames[i]));
        }
    }
    if (mixerPanel_) {
        // Sincroniza os faders do MIXER MIDI 16 (CH 9..16) com os volumes do estilo.
        static const int kFaderChIdx[8] = {8, 9, 7, 10, 11, 12, 13, 14};
        const auto* tr = (doc.tracks.size() >= 8) ? &doc.tracks
                         : (!doc.elements.isEmpty() && !doc.elements[0].cvs.isEmpty() &&
                            !doc.elements[0].cvs[0].tracks.isEmpty())
                               ? &doc.elements[0].cvs[0].tracks
                               : nullptr;
        if (tr) {
            for (int i = 0; i < 8 && i < tr->size(); ++i) {
                mixerPanel_->setMidiChannelVolume(kFaderChIdx[i],
                                                  std::clamp(tr->at(i).expression, 0, 127));
            }
        }
    }
    korgStyleLoaded_ = true;
    korgChordRecognizer_.clear();
    if (korgStylePlayer_) {
        korgStylePlayer_->setChord(0, 0, -1, false);
    }
    return true;
}

void MainWindow::configureKorgStripForDocument(const core::KorgStyleDocument& doc) {
    if (!rhythmStrip_) {
        return;
    }
    QVector<bool> avail(15, false);
    const int count = static_cast<int>(doc.elements.size());
    const int n = count < 15 ? count : 15;
    for (int i = 0; i < n; ++i) {
        bool any = false;
        for (const auto& cv : doc.elements[i].cvs) {
            if (cv.available) {
                any = true;
                break;
            }
        }
        avail[i] = any;
    }
    rhythmStrip_->setKorgElementMode(true);
    rhythmStrip_->setElementAvailability(avail);
    rhythmStrip_->setPendingElement(-1);
    const int active = korgStylePlayer_ ? static_cast<int>(korgStylePlayer_->activeElement()) : 0;
    lastAppliedKorgElement_ = active;
    rhythmStrip_->setActiveElement(active);
}

QString MainWindow::korgElementName(int elementId) {
    static const char* kNames[15] = {"MAIN A", "MAIN B", "MAIN C", "MAIN D", "INTRO 1",
                                     "INTRO 2", "FILL 1", "FILL 2", "END 1", "END 2",
                                     "BREAK", "INTRO 3", "END 3", "FILL 3", "FILL 4"};
    if (elementId < 0 || elementId >= 15) {
        return QStringLiteral("?");
    }
    return QString::fromLatin1(kNames[elementId]);
}

} // namespace prosound::ui
