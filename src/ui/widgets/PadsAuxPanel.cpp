#include "ui/widgets/PadsAuxPanel.hpp"
#include "ui/widgets/ChannelStrip.hpp"

#include <QButtonGroup>
#include <QDial>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QStackedWidget>
#include <QStyle>
#include <QVariant>
#include <QVBoxLayout>
#include <algorithm>
#include <array>
#include <utility>

namespace prosound::ui {

PadsAuxPanel::PadsAuxPanel(QWidget* parent) : QWidget(parent) {
    auto* auxCol = new QVBoxLayout(this);
    auxCol->setContentsMargins(0, 0, 0, 0);
    auxCol->setSpacing(8);

    // (A) PADS Card: Part 1 / Part 2 top + 2x4 named pads + PADS volume & STOP side by side
    auto* padsCard = new QFrame(this);
    padsCard->setObjectName("panelCard");
    auto* padsCardLayout = new QVBoxLayout(padsCard);
    padsCardLayout->setContentsMargins(10, 8, 10, 8);
    padsCardLayout->setSpacing(6);

    auto* sidePadPartBar = new QHBoxLayout();
    sidePadPartBar->setSpacing(4);
    auto* sidePadPartGroup = new QButtonGroup(padsCard);
    sidePadPartGroup->setExclusive(true);
    auto* sidePart1Btn = new QPushButton("Part 1 (1–8)", padsCard);
    auto* sidePart2Btn = new QPushButton("Part 2 (9–16)", padsCard);
    sidePart1Btn->setCheckable(true);
    sidePart1Btn->setChecked(true);
    sidePart2Btn->setCheckable(true);
    for (auto* pb : {sidePart1Btn, sidePart2Btn}) {
        pb->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        pb->setObjectName("padPartBtn");
        sidePadPartGroup->addButton(pb);
        sidePadPartBar->addWidget(pb);
    }
    padsCardLayout->addLayout(sidePadPartBar);

    const std::array<QString, 16> sidePadNames = {
        "Shaker Loop", "Tambourine", "Guitar Strum", "Arp Synth",
        "Conga Pattern", "Bongo Groove", "Cabasa", "Claps",
        "Brass Hit", "Strings Swell", "Piano Arp", "Bass Riff",
        "Wind Chimes", "Crash FX", "Vinyl Scratch", "Sub Drop"
    };
    auto* sidePadsStack = new QStackedWidget(padsCard);
    for (int p = 0; p < 2; ++p) {
        auto* pageW = new QWidget(sidePadsStack);
        auto* padsGrid = new QGridLayout(pageW);
        padsGrid->setContentsMargins(0, 0, 0, 0);
        padsGrid->setSpacing(5);
        for (int i = 0; i < 8; ++i) {
            const int padIdx = p * 8 + i;
            const int row = i % 4;
            const int col = i / 4;
            auto* padBtn = new QPushButton(QString("%1: %2").arg(padIdx + 1).arg(sidePadNames[padIdx]), pageW);
            padBtn->setCheckable(true);
            padBtn->setMinimumHeight(30);
            padBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            padBtn->setObjectName("sidePadBtn");
            connect(padBtn, &QPushButton::clicked, this, [this, padIdx, sidePadNames]() {
                emit padTriggered(padIdx, sidePadNames[padIdx]);
            });
            padsGrid->addWidget(padBtn, row, col);
        }
        sidePadsStack->addWidget(pageW);
    }
    connect(sidePart1Btn, &QPushButton::clicked, sidePadsStack, [sidePadsStack]() { sidePadsStack->setCurrentIndex(0); });
    connect(sidePart2Btn, &QPushButton::clicked, sidePadsStack, [sidePadsStack]() { sidePadsStack->setCurrentIndex(1); });
    padsCardLayout->addWidget(sidePadsStack);

    auto* padsVolStopRow = new QHBoxLayout();
    padsVolStopRow->setSpacing(8);
    padsVolStopRow->addWidget(new ChannelStrip("PADS", "", "#ffcc80", false, padsCard), 1);
    auto* stopPadsSideBtn = new QPushButton("STOP", padsCard);
    stopPadsSideBtn->setFixedSize(54, 24);
    stopPadsSideBtn->setObjectName("stopPadsBtn");
    padsVolStopRow->addWidget(stopPadsSideBtn, 0, Qt::AlignBottom);
    padsCardLayout->addLayout(padsVolStopRow);
    auxCol->addWidget(padsCard, 0);

    // (B) General Controls Card: VALUE, OCT/TR, BALANCE, MASTER
    auto* auxBox = new QFrame(this);
    auxBox->setObjectName("panelCard");
    auto* auxLayout = new QVBoxLayout(auxBox);
    auxLayout->setContentsMargins(10, 10, 10, 10);
    auxLayout->setSpacing(10);

    auto* dialOctTrRow = new QHBoxLayout();
    dialOctTrRow->setSpacing(8);
    auto* dialCol = new QVBoxLayout();
    auto* dialTitle = new QLabel("VALUE", auxBox);
    dialTitle->setAlignment(Qt::AlignCenter);
    dialTitle->setObjectName("auxTitle");
    valueDial_ = new QDial(auxBox);
    valueDial_->setRange(30, 300);
    valueDial_->setValue(120);
    valueDial_->setNotchesVisible(true);
    valueDial_->setFixedSize(54, 54);
    connect(valueDial_, &QDial::valueChanged, this, &PadsAuxPanel::bpmChanged);
    dialCol->addWidget(dialTitle);
    dialCol->addWidget(valueDial_, 0, Qt::AlignCenter);
    dialOctTrRow->addLayout(dialCol);

    auto makeCompactHwBtn = [this](const QString& text, const QString& ledColor) {
        auto* container = new QWidget(this);
        container->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        auto* col = new QVBoxLayout(container);
        col->setContentsMargins(0, 0, 0, 0);
        col->setSpacing(2);

        auto* lbl = new QLabel(text, container);
        lbl->setAlignment(Qt::AlignCenter);
        lbl->setObjectName("hwCompactLabel");
        lbl->setMinimumWidth(lbl->sizeHint().width() + 4);

        auto* btn = new QPushButton("", container);
        btn->setFixedSize(42, 18);
        btn->setObjectName("hwCompactBtn");

        auto* ledLayout = new QHBoxLayout(btn);
        ledLayout->setContentsMargins(5, 0, 5, 0);
        auto* led = new QFrame(btn);
        led->setFixedHeight(4);
        led->setAttribute(Qt::WA_TransparentForMouseEvents);
        led->setObjectName("hwLed");
        led->setProperty("ledRole", (ledColor == QLatin1String("#ffb74d")) ? QStringLiteral("orange") : QStringLiteral("sky"));
        auto updateLed = [led](bool on) {
            led->setProperty("ledOn", on);
            led->style()->unpolish(led);
            led->style()->polish(led);
        };
        updateLed(false);
        connect(btn, &QPushButton::pressed, btn, [updateLed]() { updateLed(true); });
        connect(btn, &QPushButton::released, btn, [updateLed]() { updateLed(false); });
        ledLayout->addWidget(led);

        col->addWidget(lbl);
        col->addWidget(btn);
        return std::pair<QWidget*, QPushButton*>{container, btn};
    };

    auto* octTrCol = new QVBoxLayout();
    octTrCol->setSpacing(6);
    auto* octRow = new QHBoxLayout();
    auto [octDownW, octDown] = makeCompactHwBtn("OCT -", "#4fc3f7");
    octaveLabel_ = new QLabel("OCT: 0", auxBox);
    octaveLabel_->setAlignment(Qt::AlignCenter);
    octaveLabel_->setObjectName("octaveLabel");
    auto [octUpW, octUp] = makeCompactHwBtn("OCT +", "#4fc3f7");
    connect(octDown, &QPushButton::clicked, this, [this]() {
        octave_ = std::max(-3, octave_ - 1);
        octaveLabel_->setText(QString("OCT: %1").arg(octave_));
        emit octaveChanged(octave_);
    });
    connect(octUp, &QPushButton::clicked, this, [this]() {
        octave_ = std::min(3, octave_ + 1);
        octaveLabel_->setText(QString("OCT: %1").arg(octave_));
        emit octaveChanged(octave_);
    });
    octRow->addWidget(octDownW);
    octRow->addWidget(octaveLabel_);
    octRow->addWidget(octUpW);
    octTrCol->addLayout(octRow);

    auto* trRow = new QHBoxLayout();
    auto [trDownW, trDown] = makeCompactHwBtn("TR -", "#ffb74d");
    transposeLabel_ = new QLabel("TR: 0", auxBox);
    transposeLabel_->setAlignment(Qt::AlignCenter);
    transposeLabel_->setObjectName("transposeLabel");
    auto [trUpW, trUp] = makeCompactHwBtn("TR +", "#ffb74d");
    connect(trDown, &QPushButton::clicked, this, [this]() {
        transpose_ = std::max(-12, transpose_ - 1);
        transposeLabel_->setText(QString("TR: %1").arg(transpose_));
        emit transposeChanged(transpose_);
    });
    connect(trUp, &QPushButton::clicked, this, [this]() {
        transpose_ = std::min(12, transpose_ + 1);
        transposeLabel_->setText(QString("TR: %1").arg(transpose_));
        emit transposeChanged(transpose_);
    });
    trRow->addWidget(trDownW);
    trRow->addWidget(transposeLabel_);
    trRow->addWidget(trUpW);
    octTrCol->addLayout(trRow);

    dialOctTrRow->addLayout(octTrCol, 1);
    auxLayout->addLayout(dialOctTrRow);

    // Korg-style BALANCE fader
    auto* balCol = new QVBoxLayout();
    balCol->setContentsMargins(6, 2, 0, 2);
    balCol->setSpacing(2);

    auto* balHeader = new QHBoxLayout();
    auto* balLbl = new QLabel("BALANCE: CENTER (0)", auxBox);
    balLbl->setObjectName("balanceLabel");
    balLbl->setProperty("balState", QStringLiteral("center"));
    auto* balCenterBtn = new QPushButton("C", auxBox);
    balCenterBtn->setFixedSize(22, 18);
    balCenterBtn->setToolTip("Centralizar Balance (0)");
    balCenterBtn->setObjectName("balCenterBtn");
    balHeader->addWidget(balLbl);
    balHeader->addStretch(1);
    balHeader->addWidget(balCenterBtn);

    auto* balSlider = new QSlider(Qt::Horizontal, auxBox);
    balSlider->setRange(-64, 64);
    balSlider->setValue(0);
    balSlider->setObjectName("balanceSlider");

    connect(balSlider, &QSlider::valueChanged, this, [balLbl](int val) {
        if (val == 0) {
            balLbl->setText("BALANCE: CENTER (0)");
            balLbl->setProperty("balState", QStringLiteral("center"));
        } else if (val < 0) {
            balLbl->setText(QString("BALANCE: STYLE +%1").arg(-val));
            balLbl->setProperty("balState", QStringLiteral("style"));
        } else {
            balLbl->setText(QString("BALANCE: KBD +%1").arg(val));
            balLbl->setProperty("balState", QStringLiteral("kbd"));
        }
        balLbl->style()->unpolish(balLbl);
        balLbl->style()->polish(balLbl);
    });
    connect(balCenterBtn, &QPushButton::clicked, balSlider, [balSlider]() {
        balSlider->setValue(0);
    });

    balCol->addLayout(balHeader);
    balCol->addWidget(balSlider);
    auxLayout->addLayout(balCol);

    auxLayout->addWidget(new ChannelStrip("MASTER", "", "#ffffff", false, auxBox));

    // Fase 4/5 - controles Korg: SYNC STOP / BASS INVERSION / MANUAL BASS
    auto* korgToggleRow = new QHBoxLayout();
    korgToggleRow->setSpacing(6);
    syncStopBtn_ = new QPushButton(QStringLiteral("SYNC STOP"), auxBox);
    syncStopBtn_->setCheckable(true);
    syncStopBtn_->setObjectName(QStringLiteral("auxSyncStopBtn"));
    syncStopBtn_->setToolTip(QStringLiteral("Para o ritmo quando todas as teclas forem soltas"));
    syncStopBtn_->setMinimumHeight(24);
    connect(syncStopBtn_, &QPushButton::toggled, this, &PadsAuxPanel::syncStopToggled);
    korgToggleRow->addWidget(syncStopBtn_);
    bassInvBtn_ = new QPushButton(QStringLiteral("BASS INV"), auxBox);
    bassInvBtn_->setCheckable(true);
    bassInvBtn_->setObjectName(QStringLiteral("auxBassInvBtn"));
    bassInvBtn_->setToolTip(QStringLiteral("Baixo segue a nota mais grave do acorde ao inves da fundamental"));
    bassInvBtn_->setMinimumHeight(24);
    connect(bassInvBtn_, &QPushButton::toggled, this, &PadsAuxPanel::bassInversionToggled);
    korgToggleRow->addWidget(bassInvBtn_);
    manualBassBtn_ = new QPushButton(QStringLiteral("MAN BASS"), auxBox);
    manualBassBtn_->setCheckable(true);
    manualBassBtn_->setObjectName(QStringLiteral("auxManualBassBtn"));
    manualBassBtn_->setToolTip(QStringLiteral("Silencia o baixo do estilo e toca o baixo manual"));
    manualBassBtn_->setMinimumHeight(24);
    connect(manualBassBtn_, &QPushButton::toggled, this, &PadsAuxPanel::manualBassToggled);
    korgToggleRow->addWidget(manualBassBtn_);
    auxLayout->addLayout(korgToggleRow);

    // Fase 5 - STS 1..4 (Control channel) + TEMPO LOCK / MEMORY / STYLE CHANGE
    auto* stsRow = new QHBoxLayout();
    stsRow->setSpacing(6);
    for (int i = 0; i < 4; ++i) {
        auto* b = new QPushButton(QStringLiteral("STS %1").arg(i + 1), auxBox);
        b->setObjectName(QStringLiteral("auxSts%1Btn").arg(i + 1));
        b->setToolTip(QStringLiteral("Seleciona STS %1 no KORG (PC %2 no canal Control)").arg(i + 1).arg(64 + i));
        b->setMinimumHeight(24);
        connect(b, &QPushButton::clicked, this, [this, i]() { emit stsSelected(i); });
        stsBtns_[static_cast<std::size_t>(i)] = b;
        stsRow->addWidget(b);
    }
    auxLayout->addLayout(stsRow);

    auto* extraRow = new QHBoxLayout();
    extraRow->setSpacing(6);
    tempoLockBtn_ = new QPushButton(QStringLiteral("TEMPO LOCK"), auxBox);
    tempoLockBtn_->setCheckable(true);
    tempoLockBtn_->setObjectName(QStringLiteral("auxTempoLockBtn"));
    tempoLockBtn_->setToolTip(QStringLiteral("Mantem o BPM ao carregar outro estilo"));
    tempoLockBtn_->setMinimumHeight(24);
    connect(tempoLockBtn_, &QPushButton::toggled, this, &PadsAuxPanel::tempoLockToggled);
    extraRow->addWidget(tempoLockBtn_);
    memoryBtn_ = new QPushButton(QStringLiteral("MEMORY"), auxBox);
    memoryBtn_->setCheckable(true);
    memoryBtn_->setObjectName(QStringLiteral("auxMemoryBtn"));
    memoryBtn_->setToolTip(QStringLiteral("Liga: guarda BPM/mixer/toggles. Desliga: restaura"));
    memoryBtn_->setMinimumHeight(24);
    connect(memoryBtn_, &QPushButton::toggled, this, &PadsAuxPanel::memoryToggled);
    extraRow->addWidget(memoryBtn_);
    styleChangeBtn_ = new QPushButton(QStringLiteral("STYLE CHG"), auxBox);
    styleChangeBtn_->setObjectName(QStringLiteral("auxStyleChangeBtn"));
    styleChangeBtn_->setToolTip(QStringLiteral("Alterna entre o estilo atual e o anterior"));
    styleChangeBtn_->setMinimumHeight(24);
    connect(styleChangeBtn_, &QPushButton::clicked, this, &PadsAuxPanel::styleChangeRequested);
    extraRow->addWidget(styleChangeBtn_);
    auxLayout->addLayout(extraRow);
    auxLayout->addStretch(1);
    auxCol->addWidget(auxBox, 1);
}

void PadsAuxPanel::setBpmValue(int bpm) {
    if (valueDial_ && valueDial_->value() != bpm) {
        valueDial_->blockSignals(true);
        valueDial_->setValue(bpm);
        valueDial_->blockSignals(false);
    }
}

} // namespace prosound::ui
