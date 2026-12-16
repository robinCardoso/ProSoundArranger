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
#include <QDir>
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
    auto* padsAuxPanel = new PadsAuxPanel(leftWorkspace);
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
            const auto next = dlg.selectedMode();
            if (midiOutput_) {
                midiOutput_->setOperationMode(next);
            }
            if (libraryController_) {
                libraryController_->setOperationMode(next);
            }
            lcdPanel_->setOperationModeBadge(next);
        }
    });
    connect(lcdPanel_, &LcdPanel::deviceVerificationClicked, this, [this]() {
        const auto st = (midiOutput_ && midiOutput_->isOpen())
            ? midi::DeviceVerificationState::PortOpenUnverified
            : midi::DeviceVerificationState::Disconnected;
        const QString port = midiOutput_ ? midiOutput_->currentPortName() : QString();
        DeviceVerificationDialog dlg(st, port, this);
        dlg.exec();
    });
    auto* regBar = new RegistrationBar(lcdPanel_, rightColumn);
    rightColLayout->addWidget(lcdPanel_, 1);
    rightColLayout->addWidget(regBar, 0);

    centerLayout->addWidget(leftWorkspace, 1);
    centerLayout->addWidget(rightColumn, 1);

    // --- Bottom Rhythm / Style Strip ---
    auto* bottomStrip = new RhythmStrip(central);

    korgStylePlayer_ = std::make_shared<core::KorgMidiStylePlayer>(
        [this](int ch, std::uint8_t status, std::uint8_t d1, std::uint8_t d2, midi::MappingTrustStatus) {
            if (!midiOutput_) return;
            if (status == 0x90) midiOutput_->sendNoteOn(ch, d1, d2);
            else if (status == 0x80) midiOutput_->sendNoteOff(ch, d1);
            else if (status == 0xB0) midiOutput_->sendControlChange(ch, d1, d2);
            else if (status == 0xC0) midiOutput_->sendProgramChange(ch, d1);
        },
        [this]() {
            if (korgRouter_) korgRouter_->panicActiveChannels();
        });

    connect(bottomStrip, &RhythmStrip::playToggled, this, [this](bool playing) {
        if (playing) korgStylePlayer_->start();
        else korgStylePlayer_->stop();
    });
    connect(bottomStrip, &RhythmStrip::variationSelected, this, [this](int idx, bool) {
        korgStylePlayer_->requestElement(static_cast<core::KorgStyleElementId>(std::clamp(idx, 0, 3)));
    });

    rootLayout->addWidget(centerArea, 1);
    rootLayout->addWidget(bottomStrip, 0);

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
    });
    connect(lcdPanel_, &LcdPanel::bpmChanged, this, [this, padsAuxPanel](int bpm) {
        padsAuxPanel->setBpmValue(bpm);
        core_.setBpm(static_cast<double>(bpm));
    });
    connect(padsAuxPanel, &PadsAuxPanel::transposeChanged, lcdPanel_, &LcdPanel::setTransposeText);
    connect(lcdPanel_, &LcdPanel::testToneToggled, this, [this](bool checked) {
        core_.setTestToneEnabled(checked);
    });

    connect(bottomStrip, &RhythmStrip::variationSelected, this, [this](int idx, bool autoFill) {
        core_.setVariation(idx);
        if (autoFill) {
            core_.triggerFill();
        }
    });
    connect(bottomStrip, &RhythmStrip::fillTriggered, this, [this](int) {
        core_.triggerFill();
    });
    connect(bottomStrip, &RhythmStrip::playToggled, this, [this](bool playing) {
        if (playing) {
            core_.play();
        } else {
            core_.stop();
        }
    });
    connect(bottomStrip, &RhythmStrip::sectionLabelRequested, lcdPanel_, &LcdPanel::setStyleStateText);

    // --- MIDI Input (RtMidi) <-> ArrangerCore <-> LcdPanel ---
    midiInput_ = new midi::MidiInputManager(this);
    midiOutput_ = new midi::MidiOutputManager(this);
    korgRouter_ = new midi::KorgMidiRouter(core_, midiOutput_, this);
    if (const QString appDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation); !appDir.isEmpty()) {
        QDir().mkpath(appDir);
        korgRouter_->setPersistencePath((appDir + "/korg_sysex.json").toStdString());
        korgRouter_->loadMappings();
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
        if (korgRouter_ && korgRouter_->outputTarget() == midi::OutputTarget::ExternalKorgMidi) {
            korgRouter_->handleIncomingNoteOn(note, vel);
            lcdPanel_->setChordText(QString::fromStdString(core_.currentChord().name));
            return;
        }
        const auto res = core_.handleMidiNoteOn(note, vel);
        lcdPanel_->setChordText(QString::fromStdString(res.name));
        if (libraryController_) {
            libraryController_->noteOn(static_cast<int>(ch), note, static_cast<float>(vel) / 127.0f);
        }
    });
    connect(midiInput_, &midi::MidiInputManager::noteOffReceived, this, [this](std::uint8_t ch, std::uint8_t note) {
        if (korgRouter_ && korgRouter_->outputTarget() == midi::OutputTarget::ExternalKorgMidi) {
            korgRouter_->handleIncomingNoteOff(note);
            lcdPanel_->setChordText(QString::fromStdString(core_.currentChord().name));
            return;
        }
        const auto res = core_.handleMidiNoteOff(note);
        lcdPanel_->setChordText(QString::fromStdString(res.name));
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
        auto refreshStyleBrowser = [stb](int catIdx, int bankIdx = -1) {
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
                    const bool isVerified = QFile::exists(fp + QStringLiteral(".verified"));
                    names.append(QStringLiteral("%1 [%2]")
                                     .arg(QFileInfo(f).completeBaseName(),
                                          isVerified ? QStringLiteral("Verified") : QStringLiteral("Draft")));
                }
            }
            stb->setItems(names);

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
                const bool isVerified = QFile::exists(fp + QStringLiteral(".verified"));
                const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(userIdx);
                const QString bankLabel = QStringLiteral("U%1 - %2").arg(userIdx + 1).arg(cats.value(std::clamp(stb->currentBankIndex(), 0, 15)));

                int internalIdx = 0;
                QFile mf(fp + QStringLiteral(".meta.json"));
                if (mf.open(QIODevice::ReadOnly)) {
                    internalIdx = QJsonDocument::fromJson(mf.readAll()).object().value(QStringLiteral("internalIndex")).toInt(0);
                }
                core::KorgStyleBank bank;
                if (bank.loadFromFile(fp)) {
                    const auto doc = bank.parseStyleByIndex(internalIdx);
                    korgStylePlayer_->setDocument(doc, isVerified ? midi::MappingTrustStatus::Verified : midi::MappingTrustStatus::Draft);
                }

                lcdPanel_->setStyleStateText(
                    QStringLiteral("%1 [%2]").arg(baseName, isVerified ? QStringLiteral("Verified") : QStringLiteral("Draft")));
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

        connect(stb, &BrowserView::promoteRequested, this, [this, refreshStyleBrowser, stb](int, int absSlot) {
            if (!midiOutput_ || midiOutput_->operationMode() != midi::OperationMode::Laboratory) {
                QMessageBox::information(
                    this,
                    QStringLiteral("Promover para Verified"),
                    QStringLiteral("Mude para o modo Laboratory (LAB) para testar e promover ritmos para Verified."));
                return;
            }
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot < 0 || absSlot >= files.size()) {
                return;
            }
            const QString filePath = dir.filePath(files[absSlot]);
            const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
            const bool alreadyVerified = QFile::exists(filePath + QStringLiteral(".verified"));
            if (alreadyVerified) {
                const auto res = QMessageBox::question(
                    this,
                    QStringLiteral("Rebaixar para Draft"),
                    QStringLiteral("'%1' está Verified. Deseja voltar para Draft?").arg(baseName),
                    QMessageBox::Yes | QMessageBox::No);
                if (res == QMessageBox::Yes && core::SetStyleImporter::demoteStyleToDraft(filePath)) {
                    refreshStyleBrowser(userIdx);
                    lcdPanel_->setStyleStateText(QStringLiteral("%1 voltou para Draft").arg(baseName));
                }
                return;
            }
            const auto res = QMessageBox::question(
                this,
                QStringLiteral("Promover para Verified"),
                QStringLiteral("Confirmar promoção de '%1' para Verified?\nEle passará a ser liberado em LiveShow.").arg(baseName),
                QMessageBox::Yes | QMessageBox::No);
            if (res != QMessageBox::Yes) {
                return;
            }
            if (core::SetStyleImporter::promoteStyleToVerified(filePath, midiOutput_->operationMode())) {
                refreshStyleBrowser(userIdx);
                lcdPanel_->setStyleStateText(QStringLiteral("%1 promovido para Verified").arg(baseName));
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
        auto refreshStyleBrowser = [stb](int catIdx, int bankIdx = -1) {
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
                    const bool isVerified = QFile::exists(fp + QStringLiteral(".verified"));
                    names.append(QStringLiteral("%1 [%2]")
                                     .arg(QFileInfo(f).completeBaseName(),
                                          isVerified ? QStringLiteral("Verified") : QStringLiteral("Draft")));
                }
            }
            stb->setItems(names);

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
                const bool isVerified = QFile::exists(fp + QStringLiteral(".verified"));
                const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(userIdx);
                const QString bankLabel = QStringLiteral("U%1 - %2").arg(userIdx + 1).arg(cats.value(std::clamp(stb->currentBankIndex(), 0, 15)));

                int internalIdx = 0;
                QFile mf(fp + QStringLiteral(".meta.json"));
                if (mf.open(QIODevice::ReadOnly)) {
                    internalIdx = QJsonDocument::fromJson(mf.readAll()).object().value(QStringLiteral("internalIndex")).toInt(0);
                }
                core::KorgStyleBank bank;
                if (bank.loadFromFile(fp)) {
                    const auto doc = bank.parseStyleByIndex(internalIdx);
                    korgStylePlayer_->setDocument(doc, isVerified ? midi::MappingTrustStatus::Verified : midi::MappingTrustStatus::Draft);
                }

                lcdPanel_->setStyleStateText(
                    QStringLiteral("%1 [%2]").arg(baseName, isVerified ? QStringLiteral("Verified") : QStringLiteral("Draft")));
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

        connect(stb, &BrowserView::promoteRequested, this, [this, refreshStyleBrowser, stb](int, int absSlot) {
            if (!midiOutput_ || midiOutput_->operationMode() != midi::OperationMode::Laboratory) {
                QMessageBox::information(
                    this,
                    QStringLiteral("Promover para Verified"),
                    QStringLiteral("Mude para o modo Laboratory (LAB) para testar e promover ritmos para Verified."));
                return;
            }
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot < 0 || absSlot >= files.size()) {
                return;
            }
            const QString filePath = dir.filePath(files[absSlot]);
            const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
            const bool alreadyVerified = QFile::exists(filePath + QStringLiteral(".verified"));
            if (alreadyVerified) {
                const auto res = QMessageBox::question(
                    this,
                    QStringLiteral("Rebaixar para Draft"),
                    QStringLiteral("'%1' está Verified. Deseja voltar para Draft?").arg(baseName),
                    QMessageBox::Yes | QMessageBox::No);
                if (res == QMessageBox::Yes && core::SetStyleImporter::demoteStyleToDraft(filePath)) {
                    refreshStyleBrowser(userIdx);
                    lcdPanel_->setStyleStateText(QStringLiteral("%1 voltou para Draft").arg(baseName));
                }
                return;
            }
            const auto res = QMessageBox::question(
                this,
                QStringLiteral("Promover para Verified"),
                QStringLiteral("Confirmar promoção de '%1' para Verified?\nEle passará a ser liberado em LiveShow.").arg(baseName),
                QMessageBox::Yes | QMessageBox::No);
            if (res != QMessageBox::Yes) {
                return;
            }
            if (core::SetStyleImporter::promoteStyleToVerified(filePath, midiOutput_->operationMode())) {
                refreshStyleBrowser(userIdx);
                lcdPanel_->setStyleStateText(QStringLiteral("%1 promovido para Verified").arg(baseName));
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
        auto refreshStyleBrowser = [stb](int catIdx, int bankIdx = -1) {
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
                    const bool isVerified = QFile::exists(fp + QStringLiteral(".verified"));
                    names.append(QStringLiteral("%1 [%2]")
                                     .arg(QFileInfo(f).completeBaseName(),
                                          isVerified ? QStringLiteral("Verified") : QStringLiteral("Draft")));
                }
            }
            stb->setItems(names);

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
                const bool isVerified = QFile::exists(fp + QStringLiteral(".verified"));
                const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(userIdx);
                const QString bankLabel = QStringLiteral("U%1 - %2").arg(userIdx + 1).arg(cats.value(std::clamp(stb->currentBankIndex(), 0, 15)));

                int internalIdx = 0;
                QFile mf(fp + QStringLiteral(".meta.json"));
                if (mf.open(QIODevice::ReadOnly)) {
                    internalIdx = QJsonDocument::fromJson(mf.readAll()).object().value(QStringLiteral("internalIndex")).toInt(0);
                }
                core::KorgStyleBank bank;
                if (bank.loadFromFile(fp)) {
                    const auto doc = bank.parseStyleByIndex(internalIdx);
                    korgStylePlayer_->setDocument(doc, isVerified ? midi::MappingTrustStatus::Verified : midi::MappingTrustStatus::Draft);
                }

                lcdPanel_->setStyleStateText(
                    QStringLiteral("%1 [%2]").arg(baseName, isVerified ? QStringLiteral("Verified") : QStringLiteral("Draft")));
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

        connect(stb, &BrowserView::promoteRequested, this, [this, refreshStyleBrowser, stb](int, int absSlot) {
            if (!midiOutput_ || midiOutput_->operationMode() != midi::OperationMode::Laboratory) {
                QMessageBox::information(
                    this,
                    QStringLiteral("Promover para Verified"),
                    QStringLiteral("Mude para o modo Laboratory (LAB) para testar e promover ritmos para Verified."));
                return;
            }
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot < 0 || absSlot >= files.size()) {
                return;
            }
            const QString filePath = dir.filePath(files[absSlot]);
            const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
            const bool alreadyVerified = QFile::exists(filePath + QStringLiteral(".verified"));
            if (alreadyVerified) {
                const auto res = QMessageBox::question(
                    this,
                    QStringLiteral("Rebaixar para Draft"),
                    QStringLiteral("'%1' está Verified. Deseja voltar para Draft?").arg(baseName),
                    QMessageBox::Yes | QMessageBox::No);
                if (res == QMessageBox::Yes && core::SetStyleImporter::demoteStyleToDraft(filePath)) {
                    refreshStyleBrowser(userIdx);
                    lcdPanel_->setStyleStateText(QStringLiteral("%1 voltou para Draft").arg(baseName));
                }
                return;
            }
            const auto res = QMessageBox::question(
                this,
                QStringLiteral("Promover para Verified"),
                QStringLiteral("Confirmar promoção de '%1' para Verified?\nEle passará a ser liberado em LiveShow.").arg(baseName),
                QMessageBox::Yes | QMessageBox::No);
            if (res != QMessageBox::Yes) {
                return;
            }
            if (core::SetStyleImporter::promoteStyleToVerified(filePath, midiOutput_->operationMode())) {
                refreshStyleBrowser(userIdx);
                lcdPanel_->setStyleStateText(QStringLiteral("%1 promovido para Verified").arg(baseName));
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
        });
        connect(mixerPanel, &MixerPanel::midiChannelMuteToggled, this, [this](int ch, bool muted) {
            if (libraryController_) libraryController_->setMidiChannelMute(ch, muted);
        });
        connect(mixerPanel, &MixerPanel::midiChannelSoloToggled, this, [this](int ch, bool soloed) {
            if (libraryController_) libraryController_->setMidiChannelSolo(ch, soloed);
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
        auto refreshStyleBrowser = [stb](int catIdx, int bankIdx = -1) {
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
                    const bool isVerified = QFile::exists(fp + QStringLiteral(".verified"));
                    names.append(QStringLiteral("%1 [%2]")
                                     .arg(QFileInfo(f).completeBaseName(),
                                          isVerified ? QStringLiteral("Verified") : QStringLiteral("Draft")));
                }
            }
            stb->setItems(names);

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
                const bool isVerified = QFile::exists(fp + QStringLiteral(".verified"));
                const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(userIdx);
                const QString bankLabel = QStringLiteral("U%1 - %2").arg(userIdx + 1).arg(cats.value(std::clamp(stb->currentBankIndex(), 0, 15)));

                int internalIdx = 0;
                QFile mf(fp + QStringLiteral(".meta.json"));
                if (mf.open(QIODevice::ReadOnly)) {
                    internalIdx = QJsonDocument::fromJson(mf.readAll()).object().value(QStringLiteral("internalIndex")).toInt(0);
                }
                core::KorgStyleBank bank;
                if (bank.loadFromFile(fp)) {
                    const auto doc = bank.parseStyleByIndex(internalIdx);
                    korgStylePlayer_->setDocument(doc, isVerified ? midi::MappingTrustStatus::Verified : midi::MappingTrustStatus::Draft);
                }

                lcdPanel_->setStyleStateText(
                    QStringLiteral("%1 [%2]").arg(baseName, isVerified ? QStringLiteral("Verified") : QStringLiteral("Draft")));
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

        connect(stb, &BrowserView::promoteRequested, this, [this, refreshStyleBrowser, stb](int, int absSlot) {
            if (!midiOutput_ || midiOutput_->operationMode() != midi::OperationMode::Laboratory) {
                QMessageBox::information(
                    this,
                    QStringLiteral("Promover para Verified"),
                    QStringLiteral("Mude para o modo Laboratory (LAB) para testar e promover ritmos para Verified."));
                return;
            }
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot < 0 || absSlot >= files.size()) {
                return;
            }
            const QString filePath = dir.filePath(files[absSlot]);
            const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
            const bool alreadyVerified = QFile::exists(filePath + QStringLiteral(".verified"));
            if (alreadyVerified) {
                const auto res = QMessageBox::question(
                    this,
                    QStringLiteral("Rebaixar para Draft"),
                    QStringLiteral("'%1' está Verified. Deseja voltar para Draft?").arg(baseName),
                    QMessageBox::Yes | QMessageBox::No);
                if (res == QMessageBox::Yes && core::SetStyleImporter::demoteStyleToDraft(filePath)) {
                    refreshStyleBrowser(userIdx);
                    lcdPanel_->setStyleStateText(QStringLiteral("%1 voltou para Draft").arg(baseName));
                }
                return;
            }
            const auto res = QMessageBox::question(
                this,
                QStringLiteral("Promover para Verified"),
                QStringLiteral("Confirmar promoção de '%1' para Verified?\nEle passará a ser liberado em LiveShow.").arg(baseName),
                QMessageBox::Yes | QMessageBox::No);
            if (res != QMessageBox::Yes) {
                return;
            }
            if (core::SetStyleImporter::promoteStyleToVerified(filePath, midiOutput_->operationMode())) {
                refreshStyleBrowser(userIdx);
                lcdPanel_->setStyleStateText(QStringLiteral("%1 promovido para Verified").arg(baseName));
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
        auto refreshStyleBrowser = [stb](int catIdx, int bankIdx = -1) {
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
                    const bool isVerified = QFile::exists(fp + QStringLiteral(".verified"));
                    names.append(QStringLiteral("%1 [%2]")
                                     .arg(QFileInfo(f).completeBaseName(),
                                          isVerified ? QStringLiteral("Verified") : QStringLiteral("Draft")));
                }
            }
            stb->setItems(names);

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
                const bool isVerified = QFile::exists(fp + QStringLiteral(".verified"));
                const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(userIdx);
                const QString bankLabel = QStringLiteral("U%1 - %2").arg(userIdx + 1).arg(cats.value(std::clamp(stb->currentBankIndex(), 0, 15)));

                int internalIdx = 0;
                QFile mf(fp + QStringLiteral(".meta.json"));
                if (mf.open(QIODevice::ReadOnly)) {
                    internalIdx = QJsonDocument::fromJson(mf.readAll()).object().value(QStringLiteral("internalIndex")).toInt(0);
                }
                core::KorgStyleBank bank;
                if (bank.loadFromFile(fp)) {
                    const auto doc = bank.parseStyleByIndex(internalIdx);
                    korgStylePlayer_->setDocument(doc, isVerified ? midi::MappingTrustStatus::Verified : midi::MappingTrustStatus::Draft);
                }

                lcdPanel_->setStyleStateText(
                    QStringLiteral("%1 [%2]").arg(baseName, isVerified ? QStringLiteral("Verified") : QStringLiteral("Draft")));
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

        connect(stb, &BrowserView::promoteRequested, this, [this, refreshStyleBrowser, stb](int, int absSlot) {
            if (!midiOutput_ || midiOutput_->operationMode() != midi::OperationMode::Laboratory) {
                QMessageBox::information(
                    this,
                    QStringLiteral("Promover para Verified"),
                    QStringLiteral("Mude para o modo Laboratory (LAB) para testar e promover ritmos para Verified."));
                return;
            }
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot < 0 || absSlot >= files.size()) {
                return;
            }
            const QString filePath = dir.filePath(files[absSlot]);
            const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
            const bool alreadyVerified = QFile::exists(filePath + QStringLiteral(".verified"));
            if (alreadyVerified) {
                const auto res = QMessageBox::question(
                    this,
                    QStringLiteral("Rebaixar para Draft"),
                    QStringLiteral("'%1' está Verified. Deseja voltar para Draft?").arg(baseName),
                    QMessageBox::Yes | QMessageBox::No);
                if (res == QMessageBox::Yes && core::SetStyleImporter::demoteStyleToDraft(filePath)) {
                    refreshStyleBrowser(userIdx);
                    lcdPanel_->setStyleStateText(QStringLiteral("%1 voltou para Draft").arg(baseName));
                }
                return;
            }
            const auto res = QMessageBox::question(
                this,
                QStringLiteral("Promover para Verified"),
                QStringLiteral("Confirmar promoção de '%1' para Verified?\nEle passará a ser liberado em LiveShow.").arg(baseName),
                QMessageBox::Yes | QMessageBox::No);
            if (res != QMessageBox::Yes) {
                return;
            }
            if (core::SetStyleImporter::promoteStyleToVerified(filePath, midiOutput_->operationMode())) {
                refreshStyleBrowser(userIdx);
                lcdPanel_->setStyleStateText(QStringLiteral("%1 promovido para Verified").arg(baseName));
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
        auto refreshStyleBrowser = [stb](int catIdx, int bankIdx = -1) {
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
                    const bool isVerified = QFile::exists(fp + QStringLiteral(".verified"));
                    names.append(QStringLiteral("%1 [%2]")
                                     .arg(QFileInfo(f).completeBaseName(),
                                          isVerified ? QStringLiteral("Verified") : QStringLiteral("Draft")));
                }
            }
            stb->setItems(names);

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
                const bool isVerified = QFile::exists(fp + QStringLiteral(".verified"));
                const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(userIdx);
                const QString bankLabel = QStringLiteral("U%1 - %2").arg(userIdx + 1).arg(cats.value(std::clamp(stb->currentBankIndex(), 0, 15)));

                int internalIdx = 0;
                QFile mf(fp + QStringLiteral(".meta.json"));
                if (mf.open(QIODevice::ReadOnly)) {
                    internalIdx = QJsonDocument::fromJson(mf.readAll()).object().value(QStringLiteral("internalIndex")).toInt(0);
                }
                core::KorgStyleBank bank;
                if (bank.loadFromFile(fp)) {
                    const auto doc = bank.parseStyleByIndex(internalIdx);
                    korgStylePlayer_->setDocument(doc, isVerified ? midi::MappingTrustStatus::Verified : midi::MappingTrustStatus::Draft);
                }

                lcdPanel_->setStyleStateText(
                    QStringLiteral("%1 [%2]").arg(baseName, isVerified ? QStringLiteral("Verified") : QStringLiteral("Draft")));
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

        connect(stb, &BrowserView::promoteRequested, this, [this, refreshStyleBrowser, stb](int, int absSlot) {
            if (!midiOutput_ || midiOutput_->operationMode() != midi::OperationMode::Laboratory) {
                QMessageBox::information(
                    this,
                    QStringLiteral("Promover para Verified"),
                    QStringLiteral("Mude para o modo Laboratory (LAB) para testar e promover ritmos para Verified."));
                return;
            }
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot < 0 || absSlot >= files.size()) {
                return;
            }
            const QString filePath = dir.filePath(files[absSlot]);
            const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
            const bool alreadyVerified = QFile::exists(filePath + QStringLiteral(".verified"));
            if (alreadyVerified) {
                const auto res = QMessageBox::question(
                    this,
                    QStringLiteral("Rebaixar para Draft"),
                    QStringLiteral("'%1' está Verified. Deseja voltar para Draft?").arg(baseName),
                    QMessageBox::Yes | QMessageBox::No);
                if (res == QMessageBox::Yes && core::SetStyleImporter::demoteStyleToDraft(filePath)) {
                    refreshStyleBrowser(userIdx);
                    lcdPanel_->setStyleStateText(QStringLiteral("%1 voltou para Draft").arg(baseName));
                }
                return;
            }
            const auto res = QMessageBox::question(
                this,
                QStringLiteral("Promover para Verified"),
                QStringLiteral("Confirmar promoção de '%1' para Verified?\nEle passará a ser liberado em LiveShow.").arg(baseName),
                QMessageBox::Yes | QMessageBox::No);
            if (res != QMessageBox::Yes) {
                return;
            }
            if (core::SetStyleImporter::promoteStyleToVerified(filePath, midiOutput_->operationMode())) {
                refreshStyleBrowser(userIdx);
                lcdPanel_->setStyleStateText(QStringLiteral("%1 promovido para Verified").arg(baseName));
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
        auto refreshStyleBrowser = [stb](int catIdx, int bankIdx = -1) {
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
                    const bool isVerified = QFile::exists(fp + QStringLiteral(".verified"));
                    names.append(QStringLiteral("%1 [%2]")
                                     .arg(QFileInfo(f).completeBaseName(),
                                          isVerified ? QStringLiteral("Verified") : QStringLiteral("Draft")));
                }
            }
            stb->setItems(names);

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
                const bool isVerified = QFile::exists(fp + QStringLiteral(".verified"));
                const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
                const QStringList cats = core::SetStyleImporter::loadCategoryNames(userIdx);
                const QString bankLabel = QStringLiteral("U%1 - %2").arg(userIdx + 1).arg(cats.value(std::clamp(stb->currentBankIndex(), 0, 15)));

                int internalIdx = 0;
                QFile mf(fp + QStringLiteral(".meta.json"));
                if (mf.open(QIODevice::ReadOnly)) {
                    internalIdx = QJsonDocument::fromJson(mf.readAll()).object().value(QStringLiteral("internalIndex")).toInt(0);
                }
                core::KorgStyleBank bank;
                if (bank.loadFromFile(fp)) {
                    const auto doc = bank.parseStyleByIndex(internalIdx);
                    korgStylePlayer_->setDocument(doc, isVerified ? midi::MappingTrustStatus::Verified : midi::MappingTrustStatus::Draft);
                }

                lcdPanel_->setStyleStateText(
                    QStringLiteral("%1 [%2]").arg(baseName, isVerified ? QStringLiteral("Verified") : QStringLiteral("Draft")));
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

        connect(stb, &BrowserView::promoteRequested, this, [this, refreshStyleBrowser, stb](int, int absSlot) {
            if (!midiOutput_ || midiOutput_->operationMode() != midi::OperationMode::Laboratory) {
                QMessageBox::information(
                    this,
                    QStringLiteral("Promover para Verified"),
                    QStringLiteral("Mude para o modo Laboratory (LAB) para testar e promover ritmos para Verified."));
                return;
            }
            const int userIdx = std::clamp(stb->currentCategoryIndex(), 0, 9);
            const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                               .arg(QDir::currentPath())
                               .arg(userIdx + 1)
                               .arg(std::clamp(stb->currentBankIndex(), 0, 15) + 1));
            const QStringList files = dir.entryList(
                {QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                QDir::Files | QDir::Readable, QDir::Name);
            if (absSlot < 0 || absSlot >= files.size()) {
                return;
            }
            const QString filePath = dir.filePath(files[absSlot]);
            const QString baseName = QFileInfo(files[absSlot]).completeBaseName();
            const bool alreadyVerified = QFile::exists(filePath + QStringLiteral(".verified"));
            if (alreadyVerified) {
                const auto res = QMessageBox::question(
                    this,
                    QStringLiteral("Rebaixar para Draft"),
                    QStringLiteral("'%1' está Verified. Deseja voltar para Draft?").arg(baseName),
                    QMessageBox::Yes | QMessageBox::No);
                if (res == QMessageBox::Yes && core::SetStyleImporter::demoteStyleToDraft(filePath)) {
                    refreshStyleBrowser(userIdx);
                    lcdPanel_->setStyleStateText(QStringLiteral("%1 voltou para Draft").arg(baseName));
                }
                return;
            }
            const auto res = QMessageBox::question(
                this,
                QStringLiteral("Promover para Verified"),
                QStringLiteral("Confirmar promoção de '%1' para Verified?\nEle passará a ser liberado em LiveShow.").arg(baseName),
                QMessageBox::Yes | QMessageBox::No);
            if (res != QMessageBox::Yes) {
                return;
            }
            if (core::SetStyleImporter::promoteStyleToVerified(filePath, midiOutput_->operationMode())) {
                refreshStyleBrowser(userIdx);
                lcdPanel_->setStyleStateText(QStringLiteral("%1 promovido para Verified").arg(baseName));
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
    lcdPanel_->updateTelemetry(
        state.currentBar.load(std::memory_order_relaxed),
        state.currentBeat.load(std::memory_order_relaxed),
        state.activeVariation.load(std::memory_order_relaxed),
        state.lastFrameCount.load(std::memory_order_relaxed),
        state.minFrameCount.load(std::memory_order_relaxed),
        state.maxFrameCount.load(std::memory_order_relaxed),
        state.xrunCount.load(std::memory_order_relaxed));
}

} // namespace prosound::ui
