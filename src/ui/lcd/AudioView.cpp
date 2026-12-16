#include "ui/lcd/AudioView.hpp"
#include "ui/GraphicsComboHelper.hpp"

#include <QButtonGroup>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QStyle>
#include <QVariant>
#include <QVBoxLayout>

namespace prosound::ui {

namespace {
void setStatusState(QLabel* lbl, const char* state) {
    if (!lbl) return;
    lbl->setProperty("statusState", QString::fromLatin1(state));
    lbl->style()->unpolish(lbl);
    lbl->style()->polish(lbl);
}

void configureComboForGraphicsScene(QComboBox* combo) {
    GraphicsComboHelper::installOnCombo(combo);
}
} // namespace

AudioView::AudioView(QWidget* parent) : QWidget(parent) {
    setObjectName("audioView");
    setFocusPolicy(Qt::StrongFocus);

    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(10, 10, 10, 8);
    mainLayout->setSpacing(8);

    // Top sub-tab bar (mutually exclusive, styled like LcdPanel bottom tabs)
    auto* subTabBar = new QHBoxLayout();
    subTabBar->setSpacing(4);
    auto* subTabGroup = new QButtonGroup(this);
    subTabGroup->setExclusive(true);

    subTabStack_ = new QStackedWidget(this);

    const QStringList tabTitles = {"Áudio / Motor", "Portas MIDI", "Korg SysEx / Learn"};
    for (int i = 0; i < tabTitles.size(); ++i) {
        auto* tabBtn = new QPushButton(tabTitles[i], this);
        tabBtn->setCheckable(true);
        tabBtn->setChecked(i == 0);
        tabBtn->setObjectName("audioSubTabBtn");
        tabBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        subTabGroup->addButton(tabBtn, i);
        subTabBar->addWidget(tabBtn);
        connect(tabBtn, &QPushButton::clicked, this, [this, i]() {
            subTabStack_->setCurrentIndex(i);
        });
    }
    mainLayout->addLayout(subTabBar);

    // =========================================================================
    // Sub-aba 1: Áudio / Motor
    // =========================================================================
    auto* audioPage = new QWidget(subTabStack_);
    auto* audioPageLayout = new QVBoxLayout(audioPage);
    audioPageLayout->setContentsMargins(0, 2, 0, 0);
    audioPageLayout->setSpacing(8);
    audioPageLayout->setAlignment(Qt::AlignTop);

    auto* audioBox = new QFrame(audioPage);
    audioBox->setObjectName("audioCard");
    auto* audioLayout = new QVBoxLayout(audioBox);
    audioLayout->setContentsMargins(10, 10, 10, 10);
    audioLayout->setSpacing(8);
    audioLayout->setAlignment(Qt::AlignTop);

    auto* audioTitle = new QLabel("Saída de Áudio (Driver / Dispositivo)", audioBox);
    audioTitle->setObjectName("audioCardTitle");
    audioTitle->setProperty("accent", QStringLiteral("orange"));
    audioLayout->addWidget(audioTitle);

    auto* audioGrid = new QGridLayout();
    audioGrid->setContentsMargins(0, 0, 0, 0);
    audioGrid->setHorizontalSpacing(8);
    audioGrid->setVerticalSpacing(6);

    backendCombo_ = new QComboBox(audioBox);
    backendCombo_->setObjectName("audioCombo");
    backendCombo_->setFixedWidth(180);
    configureComboForGraphicsScene(backendCombo_);
    backendCombo_->addItem("WASAPI (Nativo Windows)", static_cast<int>(audio::AudioBackend::Wasapi));
    backendCombo_->addItem("ASIO (Requer SDK Steinberg)", static_cast<int>(audio::AudioBackend::Asio));

    audioDeviceCombo_ = new QComboBox(audioBox);
    audioDeviceCombo_->setObjectName("audioCombo");
    configureComboForGraphicsScene(audioDeviceCombo_);
    audioDeviceCombo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto* refreshAudioBtn = new QPushButton("Atualizar", audioBox);
    refreshAudioBtn->setObjectName("audioSecondaryBtn");
    refreshAudioBtn->setFixedWidth(96);

    audioGrid->addWidget(backendCombo_, 0, 0);
    audioGrid->addWidget(audioDeviceCombo_, 0, 1, 1, 2);
    audioGrid->addWidget(refreshAudioBtn, 0, 3);

    auto* rateBox = new QHBoxLayout();
    rateBox->setContentsMargins(0, 0, 0, 0);
    rateBox->setSpacing(6);
    auto* rateLbl = new QLabel("Taxa:", audioBox);
    rateLbl->setObjectName("audioFieldLabel");
    sampleRateCombo_ = new QComboBox(audioBox);
    sampleRateCombo_->setObjectName("audioCombo");
    sampleRateCombo_->setFixedWidth(110);
    configureComboForGraphicsScene(sampleRateCombo_);
    sampleRateCombo_->addItem("44100 Hz", 44100);
    sampleRateCombo_->addItem("48000 Hz", 48000);
    sampleRateCombo_->addItem("96000 Hz", 96000);
    sampleRateCombo_->setCurrentIndex(1);
    rateBox->addWidget(rateLbl);
    rateBox->addWidget(sampleRateCombo_);
    rateBox->addStretch(1);

    auto* bufBox = new QHBoxLayout();
    bufBox->setContentsMargins(0, 0, 0, 0);
    bufBox->setSpacing(6);
    auto* bufLbl = new QLabel("Buffer:", audioBox);
    bufLbl->setObjectName("audioFieldLabel");
    bufferSizeCombo_ = new QComboBox(audioBox);
    bufferSizeCombo_->setObjectName("audioCombo");
    bufferSizeCombo_->setFixedWidth(120);
    configureComboForGraphicsScene(bufferSizeCombo_);
    bufferSizeCombo_->addItem("128 frames", 128);
    bufferSizeCombo_->addItem("256 frames", 256);
    bufferSizeCombo_->addItem("512 frames", 512);
    bufferSizeCombo_->addItem("1024 frames", 1024);
    bufferSizeCombo_->setCurrentIndex(2);
    bufBox->addWidget(bufLbl);
    bufBox->addWidget(bufferSizeCombo_);
    bufBox->addStretch(1);

    auto* applyAudioBtn = new QPushButton("Aplicar", audioBox);
    applyAudioBtn->setObjectName("audioApplyBtn");
    applyAudioBtn->setFixedWidth(96);

    audioGrid->addLayout(rateBox, 1, 0);
    audioGrid->addLayout(bufBox, 1, 1);
    audioGrid->addWidget(applyAudioBtn, 1, 3);
    audioGrid->setColumnStretch(1, 1);
    audioGrid->setColumnStretch(2, 1);
    audioLayout->addLayout(audioGrid);

    auto* statusRow = new QHBoxLayout();
    audioStatusLabel_ = new QLabel("Status: Pronto", audioBox);
    audioStatusLabel_->setObjectName("audioStatusLabel");
    setStatusState(audioStatusLabel_, "ok");
    latencyLabel_ = new QLabel("Latência estimada: 10.67 ms", audioBox);
    latencyLabel_->setObjectName("audioLatencyLabel");
    statusRow->addWidget(audioStatusLabel_);
    statusRow->addStretch(1);
    statusRow->addWidget(latencyLabel_);
    audioLayout->addLayout(statusRow);
    audioPageLayout->addWidget(audioBox, 0);

    // Card: Motor SF2 + Destino de Saída
    auto* sf2Box = new QFrame(audioPage);
    sf2Box->setObjectName("audioCard");
    auto* sf2Outer = new QVBoxLayout(sf2Box);
    sf2Outer->setContentsMargins(10, 8, 10, 8);
    sf2Outer->setSpacing(6);
    sf2Outer->setAlignment(Qt::AlignTop);

    auto* sf2Row = new QHBoxLayout();
    sf2Row->setSpacing(8);
    auto* sf2Title = new QLabel("Motor SF2:", sf2Box);
    sf2Title->setFixedWidth(125);
    sf2Title->setObjectName("audioCardTitle");
    sf2Title->setProperty("accent", QStringLiteral("green"));

    tsfBackendBtn_ = new QPushButton("TinySoundFont (MIT)", sf2Box);
    tsfBackendBtn_->setCheckable(true);
    tsfBackendBtn_->setChecked(true);
    tsfBackendBtn_->setObjectName("audioToggleBtn");

    fluidBackendBtn_ = new QPushButton("FluidSynth (LGPL-2.1)", sf2Box);
    fluidBackendBtn_->setCheckable(true);
    fluidBackendBtn_->setObjectName("audioToggleBtn");

    connect(tsfBackendBtn_, &QPushButton::clicked, this, [this]() {
        tsfBackendBtn_->setChecked(true);
        fluidBackendBtn_->setChecked(false);
        emit sf2BackendSelected(0);
    });
    connect(fluidBackendBtn_, &QPushButton::clicked, this, [this]() {
        tsfBackendBtn_->setChecked(false);
        fluidBackendBtn_->setChecked(true);
        emit sf2BackendSelected(1);
    });

    sf2Row->addWidget(sf2Title);
    sf2Row->addWidget(tsfBackendBtn_);
    sf2Row->addWidget(fluidBackendBtn_);
    sf2Row->addStretch(1);
    sf2Outer->addLayout(sf2Row);

    auto* targetRow = new QHBoxLayout();
    targetRow->setSpacing(8);
    auto* targetTitle = new QLabel("Destino de Saída:", sf2Box);
    targetTitle->setFixedWidth(125);
    targetTitle->setObjectName("audioCardTitle");
    targetTitle->setProperty("accent", QStringLiteral("orange"));

    internalTargetBtn_ = new QPushButton("Internal SF2", sf2Box);
    internalTargetBtn_->setCheckable(true);
    internalTargetBtn_->setChecked(true);
    internalTargetBtn_->setObjectName("audioToggleBtn");

    externalKorgBtn_ = new QPushButton("External Korg MIDI", sf2Box);
    externalKorgBtn_->setCheckable(true);
    externalKorgBtn_->setObjectName("audioToggleBtn");

    connect(internalTargetBtn_, &QPushButton::clicked, this, [this]() {
        internalTargetBtn_->setChecked(true);
        externalKorgBtn_->setChecked(false);
        emit outputTargetSelected(0);
    });
    connect(externalKorgBtn_, &QPushButton::clicked, this, [this]() {
        internalTargetBtn_->setChecked(false);
        externalKorgBtn_->setChecked(true);
        emit outputTargetSelected(1);
    });

    targetRow->addWidget(targetTitle);
    targetRow->addWidget(internalTargetBtn_);
    targetRow->addWidget(externalKorgBtn_);
    targetRow->addStretch(1);
    sf2Outer->addLayout(targetRow);

    audioPageLayout->addWidget(sf2Box, 0);
    audioPageLayout->addStretch(1);
    subTabStack_->addWidget(audioPage);

    // =========================================================================
    // Sub-aba 2: Portas MIDI
    // =========================================================================
    auto* midiPage = new QWidget(subTabStack_);
    auto* midiPageLayout = new QVBoxLayout(midiPage);
    midiPageLayout->setContentsMargins(0, 2, 0, 0);
    midiPageLayout->setSpacing(8);

    // Card: Entrada MIDI (RtMidi)
    auto* midiInBox = new QFrame(midiPage);
    midiInBox->setObjectName("audioCard");
    auto* midiInLayout = new QVBoxLayout(midiInBox);
    midiInLayout->setContentsMargins(10, 8, 10, 8);
    midiInLayout->setSpacing(6);

    auto* midiTitle = new QLabel("Entrada MIDI (RtMidi)", midiInBox);
    midiTitle->setObjectName("audioCardTitle");
    midiTitle->setProperty("accent", QStringLiteral("sky"));
    midiInLayout->addWidget(midiTitle);

    auto* portRow = new QHBoxLayout();
    portRow->setSpacing(6);
    midiPortCombo_ = new QComboBox(midiInBox);
    midiPortCombo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    midiPortCombo_->setObjectName("audioCombo");
    configureComboForGraphicsScene(midiPortCombo_);

    auto* refreshBtn = new QPushButton("Atualizar", midiInBox);
    refreshBtn->setObjectName("audioSecondaryBtn");
    connectBtn_ = new QPushButton("Conectar", midiInBox);
    connectBtn_->setCheckable(true);
    connectBtn_->setObjectName("audioConnectBtn");

    portRow->addWidget(midiPortCombo_, 1);
    portRow->addWidget(refreshBtn);
    portRow->addWidget(connectBtn_);
    midiInLayout->addLayout(portRow);

    midiStatusLabel_ = new QLabel("MIDI: Desconectado", midiInBox);
    midiStatusLabel_->setObjectName("audioStatusLabel");
    setStatusState(midiStatusLabel_, "idle");
    midiInLayout->addWidget(midiStatusLabel_);
    midiPageLayout->addWidget(midiInBox);

    // Card: Saída MIDI (Korg / Externo — MIDI Out)
    auto* midiOutBox = new QFrame(midiPage);
    midiOutBox->setObjectName("audioCard");
    auto* midiOutLayout = new QVBoxLayout(midiOutBox);
    midiOutLayout->setContentsMargins(10, 8, 10, 8);
    midiOutLayout->setSpacing(6);

    auto* outTitle = new QLabel("Saída MIDI (Korg / Externo — MIDI Out)", midiOutBox);
    outTitle->setObjectName("audioCardTitle");
    outTitle->setProperty("accent", QStringLiteral("teal"));
    midiOutLayout->addWidget(outTitle);

    auto* outRow = new QHBoxLayout();
    outRow->setSpacing(6);
    midiOutPortCombo_ = new QComboBox(midiOutBox);
    midiOutPortCombo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    midiOutPortCombo_->setObjectName("audioCombo");
    configureComboForGraphicsScene(midiOutPortCombo_);

    auto* refreshOutBtn = new QPushButton("Atualizar", midiOutBox);
    refreshOutBtn->setObjectName("audioSecondaryBtn");
    connectOutBtn_ = new QPushButton("Conectar", midiOutBox);
    connectOutBtn_->setCheckable(true);
    connectOutBtn_->setObjectName("audioConnectBtn");

    outRow->addWidget(midiOutPortCombo_, 1);
    outRow->addWidget(refreshOutBtn);
    outRow->addWidget(connectOutBtn_);
    midiOutLayout->addLayout(outRow);

    midiOutStatusLabel_ = new QLabel("MIDI Out: Desconectado", midiOutBox);
    midiOutStatusLabel_->setObjectName("audioStatusLabel");
    setStatusState(midiOutStatusLabel_, "idle");
    midiOutLayout->addWidget(midiOutStatusLabel_);
    midiPageLayout->addWidget(midiOutBox);

    // Card informativo compacto: Mapa de Canais Korg
    auto* korgMapBox = new QFrame(midiPage);
    korgMapBox->setObjectName("audioCard");
    auto* korgMapLayout = new QVBoxLayout(korgMapBox);
    korgMapLayout->setContentsMargins(10, 8, 10, 8);
    korgMapLayout->setSpacing(4);

    auto* mapTitle = new QLabel("Mapa de Canais Korg (Local Control Off)", korgMapBox);
    mapTitle->setObjectName("audioCardTitle");
    mapTitle->setProperty("accent", QStringLiteral("orange"));
    auto* mapDesc = new QLabel(
        "UP1 = Ch 1   |   UP2 = Ch 2   |   UP3 = Ch 3   |   LOW = Ch 4   |   Style = Ch 9–16 (Bateria: Ch 10)",
        korgMapBox);
    mapDesc->setObjectName("audioFieldLabel");
    mapDesc->setWordWrap(true);
    korgMapLayout->addWidget(mapTitle);
    korgMapLayout->addWidget(mapDesc);
    midiPageLayout->addWidget(korgMapBox);
    midiPageLayout->addStretch(1);

    subTabStack_->addWidget(midiPage);

    // =========================================================================
    // Sub-aba 3: Korg SysEx / Learn
    // =========================================================================
    auto* sysExPage = new QWidget(subTabStack_);
    auto* sysExPageLayout = new QVBoxLayout(sysExPage);
    sysExPageLayout->setContentsMargins(0, 2, 0, 0);
    sysExPageLayout->setSpacing(8);

    // Card: Monitor MIDI + Learn
    auto* monBox = new QFrame(sysExPage);
    monBox->setObjectName("audioCard");
    auto* monLayout = new QVBoxLayout(monBox);
    monLayout->setContentsMargins(10, 8, 10, 8);
    monLayout->setSpacing(6);

    auto* monHeader = new QHBoxLayout();
    auto* monTitle = new QLabel("Monitor MIDI (Hexadecimal)", monBox);
    monTitle->setObjectName("audioCardTitle");
    monTitle->setProperty("accent", QStringLiteral("sky"));
    auto* clearLogBtn = new QPushButton("Limpar", monBox);
    clearLogBtn->setObjectName("audioSecondaryBtn");
    monHeader->addWidget(monTitle);
    monHeader->addStretch(1);
    monHeader->addWidget(clearLogBtn);
    monLayout->addLayout(monHeader);

    midiMonitorLog_ = new QPlainTextEdit(monBox);
    midiMonitorLog_->setObjectName("midiMonitorLog");
    midiMonitorLog_->setReadOnly(true);
    midiMonitorLog_->setMaximumBlockCount(100);
    midiMonitorLog_->setFixedHeight(86);
    midiMonitorLog_->setPlaceholderText("Aguardando eventos CC, ProgramChange ou SysEx...");
    monLayout->addWidget(midiMonitorLog_);

    connect(clearLogBtn, &QPushButton::clicked, midiMonitorLog_, &QPlainTextEdit::clear);

    auto* learnRow = new QHBoxLayout();
    learnRow->setSpacing(6);
    auto* actionLbl = new QLabel("Ação:", monBox);
    actionLbl->setObjectName("audioFieldLabel");

    learnActionCombo_ = new QComboBox(monBox);
    learnActionCombo_->setObjectName("audioCombo");
    configureComboForGraphicsScene(learnActionCombo_);
    for (const QString& act : {"Start/Stop", "Main A", "Main B", "Main C", "Main D", "Fill 1", "Intro 1", "Ending 1", "Break"}) {
        learnActionCombo_->addItem(act);
    }

    captureSysExBtn_ = new QPushButton("Capturar SysEx", monBox);
    captureSysExBtn_->setCheckable(true);
    captureSysExBtn_->setObjectName("audioLearnBtn");

    learnRow->addWidget(actionLbl);
    learnRow->addWidget(learnActionCombo_, 1);
    learnRow->addWidget(captureSysExBtn_);
    monLayout->addLayout(learnRow);
    sysExPageLayout->addWidget(monBox);

    // Card: Mapeamentos salvos
    auto* mapListBox = new QFrame(sysExPage);
    mapListBox->setObjectName("audioCard");
    auto* mapListLayout = new QVBoxLayout(mapListBox);
    mapListLayout->setContentsMargins(10, 8, 10, 8);
    mapListLayout->setSpacing(6);

    auto* mapListHeader = new QHBoxLayout();
    auto* mapListTitle = new QLabel("Mapeamentos SysEx Salvos", mapListBox);
    mapListTitle->setObjectName("audioCardTitle");
    mapListTitle->setProperty("accent", QStringLiteral("green"));
    auto* deleteMapBtn = new QPushButton("Excluir", mapListBox);
    deleteMapBtn->setObjectName("audioDangerBtn");
    mapListHeader->addWidget(mapListTitle);
    mapListHeader->addStretch(1);
    mapListHeader->addWidget(deleteMapBtn);
    mapListLayout->addLayout(mapListHeader);

    sysExMappingsList_ = new QListWidget(mapListBox);
    sysExMappingsList_->setObjectName("sysExMappingsList");
    mapListLayout->addWidget(sysExMappingsList_, 1);

    connect(deleteMapBtn, &QPushButton::clicked, this, [this]() {
        if (auto* item = sysExMappingsList_->currentItem()) {
            const QString actionId = item->data(Qt::UserRole).toString();
            if (!actionId.isEmpty()) {
                emit sysExMappingDeleteRequested(actionId);
            }
        }
    });

    sysExPageLayout->addWidget(mapListBox, 1);
    subTabStack_->addWidget(sysExPage);

    mainLayout->addWidget(subTabStack_, 1);

    // Bottom: Back
    auto* bottomRow = new QHBoxLayout();
    bottomRow->addStretch(1);
    auto* backBtn = new QPushButton("Voltar", this);
    backBtn->setObjectName("audioBackBtn");
    connect(backBtn, &QPushButton::clicked, this, &AudioView::backRequested);
    bottomRow->addWidget(backBtn);
    mainLayout->addLayout(bottomRow);

    // Connections
    connect(refreshBtn, &QPushButton::clicked, this, &AudioView::refreshMidiPortsRequested);
    connect(connectBtn_, &QPushButton::clicked, this, [this](bool checked) {
        if (checked) {
            if (midiPortCombo_->count() == 0 || midiPortCombo_->currentData().toInt() < 0) {
                connectBtn_->setChecked(false);
                setMidiError("Nenhum dispositivo MIDI encontrado.");
                return;
            }
            emit connectMidiPortRequested(static_cast<unsigned int>(midiPortCombo_->currentData().toInt()));
        } else {
            emit disconnectMidiRequested();
        }
    });

    connect(refreshOutBtn, &QPushButton::clicked, this, &AudioView::refreshMidiOutPortsRequested);
    connect(connectOutBtn_, &QPushButton::clicked, this, [this](bool checked) {
        if (checked) {
            if (midiOutPortCombo_->count() == 0 || midiOutPortCombo_->currentData().toInt() < 0) {
                connectOutBtn_->setChecked(false);
                setMidiOutError("Nenhuma porta MIDI Out encontrada.");
                return;
            }
            emit connectMidiOutPortRequested(static_cast<unsigned int>(midiOutPortCombo_->currentData().toInt()));
        } else {
            emit disconnectMidiOutRequested();
        }
    });

    connect(backendCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        const auto backend = static_cast<audio::AudioBackend>(backendCombo_->currentData().toInt());
        emit audioBackendSelected(backend);
    });
    connect(refreshAudioBtn, &QPushButton::clicked, this, [this]() {
        const auto backend = static_cast<audio::AudioBackend>(backendCombo_->currentData().toInt());
        emit refreshAudioDevicesRequested(backend);
    });
    connect(applyAudioBtn, &QPushButton::clicked, this, [this]() {
        audio::AudioConfig cfg;
        cfg.backend = static_cast<audio::AudioBackend>(backendCombo_->currentData().toInt());
        const int devIdx = audioDeviceCombo_->currentData().toInt();
        cfg.useDefaultDevice = (devIdx < 0);
        cfg.deviceIndex = devIdx >= 0 ? static_cast<std::uint32_t>(devIdx) : 0;
        cfg.sampleRate = static_cast<std::uint32_t>(sampleRateCombo_->currentData().toUInt());
        cfg.bufferSize = static_cast<std::uint32_t>(bufferSizeCombo_->currentData().toUInt());
        emit applyAudioConfigRequested(cfg);
    });
}

void AudioView::setMidiPorts(const QStringList& ports) {
    midiPortCombo_->clear();
    if (ports.isEmpty()) {
        midiPortCombo_->addItem("(Nenhum dispositivo MIDI)", -1);
    } else {
        for (int i = 0; i < ports.size(); ++i) {
            midiPortCombo_->addItem(ports[i], i);
        }
    }
}

void AudioView::setMidiConnectionState(bool connected, const QString& portName) {
    connectBtn_->blockSignals(true);
    connectBtn_->setChecked(connected);
    connectBtn_->setText(connected ? "Desconectar" : "Conectar");
    connectBtn_->blockSignals(false);
    if (connected) {
        midiStatusLabel_->setText(QString("MIDI: Conectado a %1").arg(portName));
        setStatusState(midiStatusLabel_, "ok");
    } else {
        midiStatusLabel_->setText("MIDI: Desconectado");
        setStatusState(midiStatusLabel_, "idle");
    }
}

void AudioView::setMidiError(const QString& errorText) {
    midiStatusLabel_->setText(QString("MIDI Erro: %1").arg(errorText));
    setStatusState(midiStatusLabel_, "error");
}

void AudioView::setAudioDevices(const QStringList& devices) {
    audioDeviceCombo_->clear();
    if (devices.isEmpty()) {
        audioDeviceCombo_->addItem("(Nenhum dispositivo disponivel)", -1);
    } else {
        audioDeviceCombo_->addItem("Dispositivo Padrao", -1);
        for (int i = 0; i < devices.size(); ++i) {
            audioDeviceCombo_->addItem(devices[i], i);
        }
    }
}

void AudioView::setAudioStatus(audio::AudioStatus status, const QString& detail, double estimatedLatencyMs) {
    const char* state = "idle";
    QString prefix = "Status";
    switch (status) {
        case audio::AudioStatus::Ready:
            state = "ok";
            prefix = "Ativo";
            break;
        case audio::AudioStatus::Unavailable:
            state = "warn";
            prefix = "Indisponivel";
            break;
        case audio::AudioStatus::Busy:
            state = "error";
            prefix = "Ocupado";
            break;
        case audio::AudioStatus::Error:
            state = "error";
            prefix = "Erro";
            break;
        case audio::AudioStatus::Uninitialized:
            break;
    }
    audioStatusLabel_->setText(detail.isEmpty() ? prefix : QString("%1: %2").arg(prefix, detail));
    setStatusState(audioStatusLabel_, state);
    latencyLabel_->setText(QString("Latência estimada: %1 ms").arg(estimatedLatencyMs, 0, 'f', 2));
}

void AudioView::setSf2BackendState(int backendIndex, bool fluidSynthAvailable) {
    if (tsfBackendBtn_) tsfBackendBtn_->setChecked(backendIndex == 0);
    if (fluidBackendBtn_) {
        fluidBackendBtn_->setEnabled(fluidSynthAvailable);
        fluidBackendBtn_->setChecked(backendIndex == 1 && fluidSynthAvailable);
        if (!fluidSynthAvailable) {
            fluidBackendBtn_->setToolTip("FluidSynth não habilitado neste build.");
        }
    }
}

void AudioView::setOutputTargetState(int targetIndex) {
    if (internalTargetBtn_) {
        internalTargetBtn_->blockSignals(true);
        internalTargetBtn_->setChecked(targetIndex == 0);
        internalTargetBtn_->blockSignals(false);
    }
    if (externalKorgBtn_) {
        externalKorgBtn_->blockSignals(true);
        externalKorgBtn_->setChecked(targetIndex == 1);
        externalKorgBtn_->blockSignals(false);
    }
}

void AudioView::setMidiOutPorts(const QStringList& ports) {
    midiOutPortCombo_->clear();
    if (ports.isEmpty()) {
        midiOutPortCombo_->addItem("(Nenhuma porta MIDI Out)", -1);
    } else {
        for (int i = 0; i < ports.size(); ++i) {
            midiOutPortCombo_->addItem(ports[i], i);
        }
    }
}

void AudioView::setMidiOutConnectionState(bool connected, const QString& portName) {
    connectOutBtn_->blockSignals(true);
    connectOutBtn_->setChecked(connected);
    connectOutBtn_->setText(connected ? "Desconectar" : "Conectar");
    connectOutBtn_->blockSignals(false);
    if (connected) {
        midiOutStatusLabel_->setText(QString("MIDI Out: Conectado em %1").arg(portName));
        setStatusState(midiOutStatusLabel_, "ok");
    } else {
        midiOutStatusLabel_->setText("MIDI Out: Desconectado");
        setStatusState(midiOutStatusLabel_, "idle");
    }
}

void AudioView::setMidiOutError(const QString& errorText) {
    connectOutBtn_->blockSignals(true);
    connectOutBtn_->setChecked(false);
    connectOutBtn_->setText("Conectar");
    connectOutBtn_->blockSignals(false);
    midiOutStatusLabel_->setText(QString("Erro MIDI Out: %1").arg(errorText));
    setStatusState(midiOutStatusLabel_, "error");
}

void AudioView::appendMidiMonitor(const QString& text, bool isSysEx) {
    if (midiMonitorLog_) {
        const QString prefix = isSysEx ? QStringLiteral("[SysEx] ") : QStringLiteral("[MIDI]  ");
        midiMonitorLog_->appendPlainText(prefix + text);
    }
    if (isSysEx && captureSysExBtn_ && captureSysExBtn_->isChecked()) {
        captureSysExBtn_->setChecked(false);
        emit sysExLearned(learnActionCombo_->currentText(), text);
    }
}

void AudioView::setSysExMappings(const QVector<QPair<QString, QString>>& mappings) {
    if (!sysExMappingsList_) return;
    sysExMappingsList_->clear();
    for (const auto& [actionId, hex] : mappings) {
        auto* item = new QListWidgetItem(QString("%1  →  %2").arg(actionId, hex), sysExMappingsList_);
        item->setData(Qt::UserRole, actionId);
    }
}

} // namespace prosound::ui
