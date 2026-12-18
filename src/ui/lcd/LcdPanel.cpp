#include "ui/lcd/LcdPanel.hpp"
#include "ui/lcd/AudioView.hpp"
#include "ui/lcd/BrowserView.hpp"
#include "ui/lcd/KbdSetView.hpp"
#include "ui/lcd/MenuView.hpp"
#include "ui/lcd/MidiPlayerView.hpp"
#include "ui/lcd/PadView.hpp"
#include "ui/lcd/SplitView.hpp"

#include <QButtonGroup>
#include <QDebug>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QStyle>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace prosound::ui {

LcdPanel::LcdPanel(bool audioBackendAvailable, bool audioInitialized, QWidget* parent)
    : QFrame(parent) {
    setObjectName("lcdPanel");
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    auto* lcdLayout = new QVBoxLayout(this);
    lcdLayout->setContentsMargins(6, 6, 6, 6);
    lcdLayout->setSpacing(6);

    // 1) Top Orange/Amber LCD Header Bar
    auto* lcdTopBar = new QFrame(this);
    lcdTopBar->setObjectName("lcdTopBar");
    auto* lcdHeader = new QHBoxLayout(lcdTopBar);
    lcdHeader->setContentsMargins(10, 4, 10, 4);
    auto* modeLbl = new QLabel("Style Play", lcdTopBar);
    modeLbl->setObjectName("lcdModeLabel");
    octTrLabel_ = new QLabel("b/#: 0", lcdTopBar);
    octTrLabel_->setObjectName("lcdOctTrLabel");
    chordLabel_ = new QLabel("Chord: Cmaj7", lcdTopBar);
    chordLabel_->setObjectName("lcdChordLabel");

    bpmSpin_ = new QSpinBox(lcdTopBar);
    bpmSpin_->setRange(0, 300);
    bpmSpin_->setValue(0);
    bpmSpin_->setSuffix(" BPM");
    bpmSpin_->setObjectName("lcdBpmSpin");
    bpmSpin_->setToolTip("BPM (Tempo): clique para o VALUE editar o tempo");
    bpmSpin_->installEventFilter(this);

    testToneButton_ = new QPushButton("440 Hz", lcdTopBar);
    testToneButton_->setCheckable(true);
    testToneButton_->setChecked(false);
    testToneButton_->setObjectName("lcdTestToneBtn");

    connect(bpmSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, &LcdPanel::bpmChanged);
    connect(testToneButton_, &QPushButton::toggled, this, &LcdPanel::testToneToggled);

    lcdHeader->addWidget(modeLbl);
    lcdHeader->addStretch(1);
    lcdHeader->addWidget(octTrLabel_);
    lcdHeader->addSpacing(16);
    lcdHeader->addWidget(chordLabel_);
    lcdHeader->addStretch(1);
    lcdHeader->addWidget(bpmSpin_);
    lcdHeader->addWidget(testToneButton_);

    opModeBadge_ = new QPushButton(this);
    opModeBadge_->setCursor(Qt::PointingHandCursor);
    opModeBadge_->setFixedHeight(22);
    opModeBadge_->setToolTip(QStringLiteral("Modo de Operação MIDI: LiveShow / Laboratory"));
    connect(opModeBadge_, &QPushButton::clicked, this, &LcdPanel::operationModeClicked);

    korgBadge_ = new QPushButton(this);
    korgBadge_->setCursor(Qt::PointingHandCursor);
    korgBadge_->setFixedHeight(22);
    korgBadge_->setToolTip(QStringLiteral("Status de verificação do teclado KORG"));
    connect(korgBadge_, &QPushButton::clicked, this, &LcdPanel::deviceVerificationClicked);

    setOperationModeBadge(midi::OperationMode::LiveShow);
    setDeviceVerificationBadge(midi::DeviceVerificationState::Disconnected);

    simBadge_ = new QLabel("SIMULADO", this);
    simBadge_->setObjectName("lcdSimBadge");
    simBadge_->setFixedHeight(22);
    simBadge_->setAlignment(Qt::AlignCenter);
    simBadge_->setToolTip(QStringLiteral("Modo Simulacao: o motor roda e loga, sem audio e sem enviar ao Korg"));
    simBadge_->setStyleSheet(
        "QLabel { background-color: #b45309; color: #ffffff; border: 1px solid #f59e0b; "
        "border-radius: 4px; font-size: 10px; font-weight: bold; padding: 0 8px; }");
    simBadge_->setVisible(false);

    lcdHeader->addWidget(opModeBadge_);
    lcdHeader->addWidget(simBadge_);
    lcdHeader->addWidget(korgBadge_);
    lcdLayout->addWidget(lcdTopBar);

    // 2) LCD Center Stacked Pages
    lcdStack_ = new QStackedWidget(this);

    kbdSetView_ = new KbdSetView(lcdStack_);
    auto* padView = new PadView(lcdStack_);
    styleBrowser_ = new BrowserView(
        {"U1", "U2", "U3", "U4", "U5", "U6", "U7", "U8", "U9", "U10"},
        {"Vazio", "Vazio", "Vazio", "Vazio", "Vazio", "Vazio", "Vazio", "Vazio",
         "Vazio", "Vazio", "Vazio", "Vazio", "Vazio", "Vazio", "Vazio", "Vazio"},
        {},
        "#ef6c00", "#ffcc80", lcdStack_);
    styleBrowser_->setImportSetVisible(true);
    styleBrowser_->setCreateEditSaveVisible(false);
    soundBrowser_ = new BrowserView(
        {"U1", "U2", "U3", "U4", "U5", "U6", "U7", "U8", "U9", "U10"},
        {"Piano", "E.Piano", "Organ", "Guitar", "Bass", "Strings", "Brass", "Synth",
         "Woodwind", "Accordion", "Pads", "Choir", "Ethnic", "SFX", "Drums", "User"},
        {},
        "#2e7d32", "#69f0ae", lcdStack_);
    auto* splitView = new SplitView(lcdStack_);
    audioView_ = new AudioView(lcdStack_);
    menuView_ = new MenuView(lcdStack_);
    midiPlayerView_ = new MidiPlayerView(lcdStack_);

    lcdStack_->addWidget(kbdSetView_);   // 0
    lcdStack_->addWidget(padView);       // 1
    lcdStack_->addWidget(styleBrowser_);  // 2
    lcdStack_->addWidget(soundBrowser_); // 3
    lcdStack_->addWidget(splitView);     // 4
    lcdStack_->addWidget(audioView_);    // 5
    lcdStack_->addWidget(menuView_);     // 6
    lcdStack_->addWidget(midiPlayerView_); // 7

    connect(kbdSetView_, &KbdSetView::styleBoxClicked, lcdStack_, [this]() { lcdStack_->setCurrentIndex(2); });
    connect(kbdSetView_, &KbdSetView::soundPartClicked, lcdStack_, [this](int) { lcdStack_->setCurrentIndex(3); });
    connect(styleBrowser_, &BrowserView::backRequested, lcdStack_, [this]() { lcdStack_->setCurrentIndex(0); });
    connect(soundBrowser_, &BrowserView::backRequested, lcdStack_, [this]() { lcdStack_->setCurrentIndex(0); });
    connect(splitView, &SplitView::backRequested, lcdStack_, [this]() { lcdStack_->setCurrentIndex(0); });
    connect(audioView_, &AudioView::backRequested, lcdStack_, [this]() { lcdStack_->setCurrentIndex(0); });
    connect(menuView_, &MenuView::backRequested, lcdStack_, [this]() { lcdStack_->setCurrentIndex(0); });
    connect(midiPlayerView_, &MidiPlayerView::backRequested, lcdStack_, [this]() { lcdStack_->setCurrentIndex(0); });

    lcdLayout->addWidget(lcdStack_, 1);
    lcdStack_->installEventFilter(this);
    connect(lcdStack_, &QStackedWidget::currentChanged, this, [this](int) {
        if (auto* w = lcdStack_->currentWidget()) {
            w->raise();
        }
    });

    // 3) Bottom LCD Tabs + Compact Audio Telemetry
    auto* tabsRow = new QHBoxLayout();
    tabsRow->setSpacing(4);
    auto* lcdTabsGroup = new QButtonGroup(this);
    lcdTabsGroup->setExclusive(true);
    for (const QString& tab : {"Kbd Set", "Pad", "Split", "Audio", "Menu"}) {
        auto* tBtn = new QPushButton(tab, this);
        tBtn->setCheckable(true);
        tBtn->setChecked(tab == "Kbd Set");
        tBtn->setObjectName("lcdTabBtn");
        lcdTabsGroup->addButton(tBtn);
        tabsRow->addWidget(tBtn);
        if (tab == "Kbd Set") {
            connect(tBtn, &QPushButton::clicked, lcdStack_, [this]() { lcdStack_->setCurrentIndex(0); });
        } else if (tab == "Pad") {
            connect(tBtn, &QPushButton::clicked, lcdStack_, [this]() { lcdStack_->setCurrentIndex(1); });
        } else if (tab == "Split") {
            connect(tBtn, &QPushButton::clicked, lcdStack_, [this]() { lcdStack_->setCurrentIndex(4); });
        } else if (tab == "Audio") {
            connect(tBtn, &QPushButton::clicked, lcdStack_, [this]() { lcdStack_->setCurrentIndex(5); });
        } else if (tab == "Menu") {
            connect(tBtn, &QPushButton::clicked, lcdStack_, [this]() { lcdStack_->setCurrentIndex(6); });
        }
    }
    lcdLayout->addLayout(tabsRow);

    auto* lcdFooter = new QHBoxLayout();
    const QString backendText = audioBackendAvailable
        ? (audioInitialized ? "WASAPI ativo" : "WASAPI erro")
        : "Modo stub";
    statusLabel_ = new QLabel(backendText, this);
    statusLabel_->setObjectName("lcdStatusLabel");
    telemetryLabel_ = new QLabel("Frames: 0 (min: 0, max: 0) | XRuns: 0", this);
    telemetryLabel_->setObjectName("lcdTelemetryLabel");
    lcdFooter->addWidget(statusLabel_);
    lcdFooter->addStretch(1);
    lcdFooter->addWidget(telemetryLabel_);
    lcdLayout->addLayout(lcdFooter);
}

void LcdPanel::setBpmValue(int bpm) {
    if (bpmSpin_ && bpmSpin_->value() != bpm) {
        bpmSpin_->blockSignals(true);
        bpmSpin_->setValue(bpm);
        bpmSpin_->blockSignals(false);
    }
}

void LcdPanel::setBpmFieldFocused(bool focused) {
    if (!bpmSpin_) return;
    bpmSpin_->setProperty("valueFocus", focused);
    bpmSpin_->style()->unpolish(bpmSpin_);
    bpmSpin_->style()->polish(bpmSpin_);
}

int LcdPanel::bpmValue() const {
    return bpmSpin_ ? bpmSpin_->value() : 0;
}

void LcdPanel::setTransposeText(int transpose) {
    if (octTrLabel_) {
        octTrLabel_->setText(QString("b/#: %1").arg(transpose));
    }
}

void LcdPanel::setChordText(const QString& chordName) {
    if (chordLabel_) {
        chordLabel_->setText(QString("Chord: %1").arg(chordName));
    }
}

void LcdPanel::setStyleStateText(const QString& text) {
    if (kbdSetView_) {
        kbdSetView_->setStyleStateText(text);
    }
}

void LcdPanel::updateTelemetry(std::uint32_t bar, std::uint32_t beat, std::uint8_t varIdx,
                               std::uint32_t lastFrames, std::uint32_t minFrames, std::uint32_t maxFrames,
                               std::uint64_t xruns, int beatsPerBar) {
    if (kbdSetView_) {
        const QChar varChar = QChar('A' + (varIdx < 4 ? varIdx : 0));
        kbdSetView_->setClockText(QString("Bar: %1 | Beat: %2 | Var: %3").arg(bar).arg(beat).arg(varChar));
        kbdSetView_->setBeatIndicator(static_cast<int>(beat), beatsPerBar);
    }
    if (telemetryLabel_) {
        telemetryLabel_->setText(
            QString("Frames: %1 (min: %2, max: %3) | XRuns: %4")
                .arg(lastFrames)
                .arg(minFrames)
                .arg(maxFrames)
                .arg(xruns));
    }
}

void LcdPanel::showMidiPlayer() {
    if (lcdStack_) {
        lcdStack_->setCurrentIndex(7);
    }
}

bool LcdPanel::eventFilter(QObject* watched, QEvent* event) {
    if (watched == bpmSpin_ && event->type() == QEvent::MouseButtonPress) {
        emit bpmFieldClicked(); // Fase 11: clique no BPM do LCD seleciona o alvo do VALUE
    }
    if (watched == lcdStack_ && event->type() == QEvent::MouseButtonPress) {
        if (auto* me = static_cast<QMouseEvent*>(event)) {
            QWidget* hit = lcdStack_->childAt(me->pos());
            qDebug() << "[LcdPanel Click] pos=" << me->pos() << "hit=" << hit
                     << (hit ? hit->objectName() : QStringLiteral("none"));
        }
    }
    return QFrame::eventFilter(watched, event);
}

void LcdPanel::setOperationModeBadge(midi::OperationMode mode) {
    if (!opModeBadge_) return;
    if (mode == midi::OperationMode::Laboratory) {
        opModeBadge_->setText(QStringLiteral("LAB"));
        opModeBadge_->setStyleSheet(QStringLiteral(
            "QPushButton { background: #4a3712; color: #ffd54f; border: 1px solid #ffb300; "
            "border-radius: 10px; padding: 2px 10px; font-weight: bold; font-size: 11px; }"));
    } else {
        opModeBadge_->setText(QStringLiteral("LIVE"));
        opModeBadge_->setStyleSheet(QStringLiteral(
            "QPushButton { background: #163826; color: #81c784; border: 1px solid #4caf50; "
            "border-radius: 10px; padding: 2px 10px; font-weight: bold; font-size: 11px; }"));
    }
}

void LcdPanel::setSimulationBadge(bool active) {
    if (simBadge_) {
        simBadge_->setVisible(active);
    }
}

void LcdPanel::setDeviceVerificationBadge(midi::DeviceVerificationState state) {
    if (!korgBadge_) return;
    switch (state) {
        case midi::DeviceVerificationState::Disconnected:
            korgBadge_->setText(QStringLiteral("KORG: Desconectado"));
            korgBadge_->setStyleSheet(QStringLiteral(
                "QPushButton { background: #262a33; color: #b0bec5; border: 1px solid #455a64; "
                "border-radius: 10px; padding: 2px 10px; font-size: 11px; }"));
            break;
        case midi::DeviceVerificationState::PortOpenUnverified:
            korgBadge_->setText(QStringLiteral("KORG: Não Verificado"));
            korgBadge_->setStyleSheet(QStringLiteral(
                "QPushButton { background: #4a3712; color: #ffd54f; border: 1px solid #ffb300; "
                "border-radius: 10px; padding: 2px 10px; font-size: 11px; }"));
            break;
        case midi::DeviceVerificationState::VerifiedKorgGeneric:
            korgBadge_->setText(QStringLiteral("KORG: Verificado"));
            korgBadge_->setStyleSheet(QStringLiteral(
                "QPushButton { background: #163826; color: #81c784; border: 1px solid #4caf50; "
                "border-radius: 10px; padding: 2px 10px; font-size: 11px; }"));
            break;
        case midi::DeviceVerificationState::VerifiedKorgPa700:
            korgBadge_->setText(QStringLiteral("KORG Pa700: Verificado"));
            korgBadge_->setStyleSheet(QStringLiteral(
                "QPushButton { background: #163826; color: #81c784; border: 1px solid #4caf50; "
                "border-radius: 10px; padding: 2px 10px; font-size: 11px; }"));
            break;
        case midi::DeviceVerificationState::VerifiedKorgPa4X:
            korgBadge_->setText(QStringLiteral("KORG Pa4X: Verificado"));
            korgBadge_->setStyleSheet(QStringLiteral(
                "QPushButton { background: #163826; color: #81c784; border: 1px solid #4caf50; "
                "border-radius: 10px; padding: 2px 10px; font-size: 11px; }"));
            break;
    }
}

} // namespace prosound::ui
