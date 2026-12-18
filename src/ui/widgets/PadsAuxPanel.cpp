#include "ui/widgets/PadsAuxPanel.hpp"
#include "ui/widgets/HwStripButton.hpp"
#include "ui/widgets/RoundKnob.hpp"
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

#include <QEvent>
#include <QSignalBlocker>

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

    // OPCAO A — linha unica: VALUE | OCT/TR (2x3) | BALANCE (+C) | MASTER
    auto* generalRow = new QHBoxLayout();
    generalRow->setSpacing(10);

    // VALUE — encoder contextual (Fase 11): edita o campo focado (None ate clicar)
    auto* valCol = new QVBoxLayout();
    valCol->setSpacing(2);
    auto* valTitle = new QLabel("VALUE", auxBox);
    valTitle->setAlignment(Qt::AlignCenter);
    valTitle->setObjectName("auxTitle");
    valueDial_ = new RoundKnob(auxBox);
    valueDial_->setRange(30, 300);
    valueDial_->setValue(120);
    valueDial_->setFixedSize(52, 52);
    bpmLabel_ = new QLabel("BPM 120", auxBox);
    bpmLabel_->setAlignment(Qt::AlignCenter);
    bpmLabel_->setObjectName("bpmValueLabel");
    connect(valueDial_, &QDial::valueChanged, this, [this](int v) {
        switch (valueTarget_) {
        case ValueTarget::None:
            break;
        case ValueTarget::Bpm:
            bpm_ = std::clamp(v, 30, 300);
            if (bpmLabel_) bpmLabel_->setText(QString("BPM %1").arg(bpm_));
            emit bpmChanged(bpm_);
            break;
        case ValueTarget::Balance:
            if (balanceDial_ && balanceDial_->value() != v) {
                balanceDial_->setValue(v); // lambda do balance atualiza label e emite balanceChanged
            }
            break;
        case ValueTarget::Master:
            if (masterDial_ && masterDial_->value() != v) {
                masterDial_->setValue(v);
            }
            break;
        case ValueTarget::Octave:
            octave_ = std::clamp(v, -3, 3);
            if (octaveLabel_) octaveLabel_->setText(QString("OCT: %1").arg(octave_));
            emit octaveChanged(octave_);
            break;
        case ValueTarget::Transpose:
            transpose_ = std::clamp(v, -12, 12);
            if (transposeLabel_) transposeLabel_->setText(QString("TR: %1").arg(transpose_));
            emit transposeChanged(transpose_);
            break;
        case ValueTarget::MixerChannel:
            emit mixerValueChanged(valueTargetMixerChannel_, std::clamp(v, 0, 127));
            break;
        }
    });
    valCol->addWidget(valTitle);
    valCol->addWidget(valueDial_, 0, Qt::AlignCenter);
    valCol->addWidget(bpmLabel_);
    generalRow->addLayout(valCol);

    // OCT / TR (2 linhas x 3)
    auto* octTrCol = new QVBoxLayout();
    octTrCol->setSpacing(4);
    auto* octRow = new QHBoxLayout();
    octRow->setSpacing(6);
    auto [octDownW, octDown] = makeCompactHwBtn("OCT -", "#4fc3f7");
    octaveLabel_ = new QLabel("OCT: 0", auxBox);
    octaveLabel_->setAlignment(Qt::AlignCenter);
    octaveLabel_->setObjectName("octaveLabel");
    auto [octUpW, octUp] = makeCompactHwBtn("OCT +", "#4fc3f7");
    connect(octDown, &QPushButton::clicked, this, [this]() {
        octave_ = std::max(-3, octave_ - 1);
        octaveLabel_->setText(QString("OCT: %1").arg(octave_));
        if (valueTarget_ == ValueTarget::Octave && valueDial_ && valueDial_->value() != octave_) {
            QSignalBlocker b(valueDial_);
            valueDial_->setValue(octave_);
        }
        emit octaveChanged(octave_);
    });
    connect(octUp, &QPushButton::clicked, this, [this]() {
        octave_ = std::min(3, octave_ + 1);
        octaveLabel_->setText(QString("OCT: %1").arg(octave_));
        if (valueTarget_ == ValueTarget::Octave && valueDial_ && valueDial_->value() != octave_) {
            QSignalBlocker b(valueDial_);
            valueDial_->setValue(octave_);
        }
        emit octaveChanged(octave_);
    });
    octRow->addWidget(octDownW);
    octRow->addWidget(octaveLabel_);
    octRow->addWidget(octUpW);
    octTrCol->addLayout(octRow);

    auto* trRow = new QHBoxLayout();
    trRow->setSpacing(6);
    auto [trDownW, trDown] = makeCompactHwBtn("TR -", "#ffb74d");
    transposeLabel_ = new QLabel("TR: 0", auxBox);
    transposeLabel_->setAlignment(Qt::AlignCenter);
    transposeLabel_->setObjectName("transposeLabel");
    auto [trUpW, trUp] = makeCompactHwBtn("TR +", "#ffb74d");
    connect(trDown, &QPushButton::clicked, this, [this]() {
        transpose_ = std::max(-12, transpose_ - 1);
        transposeLabel_->setText(QString("TR: %1").arg(transpose_));
        if (valueTarget_ == ValueTarget::Transpose && valueDial_ && valueDial_->value() != transpose_) {
            QSignalBlocker b(valueDial_);
            valueDial_->setValue(transpose_);
        }
        emit transposeChanged(transpose_);
    });
    connect(trUp, &QPushButton::clicked, this, [this]() {
        transpose_ = std::min(12, transpose_ + 1);
        transposeLabel_->setText(QString("TR: %1").arg(transpose_));
        if (valueTarget_ == ValueTarget::Transpose && valueDial_ && valueDial_->value() != transpose_) {
            QSignalBlocker b(valueDial_);
            valueDial_->setValue(transpose_);
        }
        emit transposeChanged(transpose_);
    });
    trRow->addWidget(trDownW);
    trRow->addWidget(transposeLabel_);
    trRow->addWidget(trUpW);
    octTrCol->addLayout(trRow);
    generalRow->addLayout(octTrCol);

    // BALANCE (+ botao C ao lado do titulo)
    auto* balCol = new QVBoxLayout();
    balCol->setSpacing(2);
    auto* balTitle = new QLabel("BALANCE", auxBox);
    balTitle->setAlignment(Qt::AlignCenter);
    balTitle->setObjectName("auxTitle");
    auto* balCenterBtn = new QPushButton("C", auxBox);
    balCenterBtn->setFixedSize(18, 16);
    balCenterBtn->setToolTip("Centralizar Balance (0)");
    balCenterBtn->setObjectName("balCenterBtn");
    auto* balHeader = new QHBoxLayout();
    balHeader->setSpacing(4);
    balHeader->addStretch();
    balHeader->addWidget(balTitle);
    balHeader->addWidget(balCenterBtn);
    balHeader->addStretch();
    balanceDial_ = new RoundKnob(auxBox);
    balanceDial_->setRange(-64, 64);
    balanceDial_->setSingleStep(1);
    balanceDial_->setPageStep(8);
    balanceDial_->setValue(0);
    balanceDial_->setFixedSize(52, 52);
    balanceDial_->setToolTip("Balance KORG: STYLE x KBD (centro = igual)");
    balanceLabel_ = new QLabel("CENTER (0)", auxBox);
    balanceLabel_->setAlignment(Qt::AlignCenter);
    balanceLabel_->setObjectName("balanceLabel");
    balanceLabel_->setProperty("balState", QStringLiteral("center"));
    connect(balanceDial_, &QDial::valueChanged, this, [this](int val) {
        if (val == 0) {
            balanceLabel_->setText("CENTER (0)");
            balanceLabel_->setProperty("balState", QStringLiteral("center"));
        } else if (val < 0) {
            balanceLabel_->setText(QString("STYLE +%1").arg(-val));
            balanceLabel_->setProperty("balState", QStringLiteral("style"));
        } else {
            balanceLabel_->setText(QString("KBD +%1").arg(val));
            balanceLabel_->setProperty("balState", QStringLiteral("kbd"));
        }
        balanceLabel_->style()->unpolish(balanceLabel_);
        balanceLabel_->style()->polish(balanceLabel_);
        if (valueTarget_ == ValueTarget::Balance && valueDial_ && valueDial_->value() != val) {
            QSignalBlocker b(valueDial_);
            valueDial_->setValue(val);
        }
        emit balanceChanged(val);
    });
    connect(balCenterBtn, &QPushButton::clicked, balanceDial_, [this]() { balanceDial_->setValue(0); });
    balCol->addLayout(balHeader);
    balCol->addWidget(balanceDial_, 0, Qt::AlignCenter);
    balCol->addWidget(balanceLabel_);
    generalRow->addLayout(balCol);

    // MASTER
    auto* masCol = new QVBoxLayout();
    masCol->setSpacing(2);
    auto* masTitle = new QLabel("MASTER", auxBox);
    masTitle->setAlignment(Qt::AlignCenter);
    masTitle->setObjectName("auxTitle");
    masterDial_ = new RoundKnob(auxBox);
    masterDial_->setRange(0, 127);
    masterDial_->setSingleStep(1);
    masterDial_->setPageStep(8);
    masterDial_->setValue(127);
    masterDial_->setFixedSize(52, 52);
    masterDial_->setToolTip("Master Volume: volume geral de tudo que sai do sistema");
    masterLabel_ = new QLabel("100%", auxBox);
    masterLabel_->setAlignment(Qt::AlignCenter);
    masterLabel_->setObjectName("masterLabel");
    connect(masterDial_, &QDial::valueChanged, this, [this](int val) {
        masterLabel_->setText(QString("%1%").arg((val * 100 + 63) / 127));
        if (valueTarget_ == ValueTarget::Master && valueDial_ && valueDial_->value() != val) {
            QSignalBlocker b(valueDial_);
            valueDial_->setValue(val);
        }
        emit masterVolumeChanged(val);
    });
    masCol->addWidget(masTitle);
    masCol->addWidget(masterDial_, 0, Qt::AlignCenter);
    masCol->addWidget(masterLabel_);
    generalRow->addLayout(masCol);

    auxLayout->addLayout(generalRow);
    auxCol->addWidget(auxBox, 0);
    auxCol->addStretch(1);

    // (C) KORG CONTROLS Card — padrao da barra inferior (label + hwStripBtn + LED)
    auto* korgCard = new QFrame(this);
    korgCard->setObjectName("panelCard");
    auto* korgLayout = new QVBoxLayout(korgCard);
    korgLayout->setContentsMargins(10, 8, 10, 8);
    korgLayout->setSpacing(6);
    auto* korgTitle = new QLabel("KORG CONTROLS", korgCard);
    korgTitle->setObjectName("auxTitle");
    korgLayout->addWidget(korgTitle);

    auto makeHw = [this, korgCard](const QString& text, const QString& color, HwStripButton::Mode mode) {
        return new HwStripButton(text, color, mode, korgCard);
    };

    // Linha 1 (toggles): BASS INV / MAN BASS / TEMPO LOCK / MEMORY
    auto* korgRow1 = new QHBoxLayout();
    korgRow1->setSpacing(6);
    auto* bassInvHw = makeHw("BASS INV", "#ffb300", HwStripButton::Mode::Toggle);
    bassInvHw->setToolTip("Baixo segue a nota mais grave do acorde (inversao)");
    connect(bassInvHw, &HwStripButton::toggled, this, &PadsAuxPanel::bassInversionToggled);
    korgRow1->addWidget(bassInvHw);
    bassInvBtn_ = bassInvHw->button();
    auto* manualBassHw = makeHw("MAN BASS", "#ffb300", HwStripButton::Mode::Toggle);
    manualBassHw->setToolTip("Silencia o baixo do estilo e toca o baixo manual");
    connect(manualBassHw, &HwStripButton::toggled, this, &PadsAuxPanel::manualBassToggled);
    korgRow1->addWidget(manualBassHw);
    manualBassBtn_ = manualBassHw->button();
    auto* tempoLockHw = makeHw("TEMPO LOCK", "#ffb300", HwStripButton::Mode::Toggle);
    tempoLockHw->setToolTip("Mantem o BPM ao carregar outro estilo");
    connect(tempoLockHw, &HwStripButton::toggled, this, &PadsAuxPanel::tempoLockToggled);
    korgRow1->addWidget(tempoLockHw);
    tempoLockBtn_ = tempoLockHw->button();
    auto* snapHw = makeHw("SNAPSHOT", "#ffb300", HwStripButton::Mode::Toggle);
    snapHw->setToolTip("Liga: guarda BPM/mixer/toggles. Desliga: restaura");
    connect(snapHw, &HwStripButton::toggled, this, &PadsAuxPanel::snapshotToggled);
    korgRow1->addWidget(snapHw);
    snapshotBtn_ = snapHw->button();
    korgLayout->addLayout(korgRow1);

    // Linha 2: STS 1..4 + STYLE CHG (momentary)
    auto* korgRow2 = new QHBoxLayout();
    korgRow2->setSpacing(6);
    for (int i = 0; i < 4; ++i) {
        auto* stsHw = makeHw(QStringLiteral("STS %1").arg(i + 1), "#4fc3f7", HwStripButton::Mode::Momentary);
        stsHw->setToolTip(QStringLiteral("Seleciona STS %1 no KORG (PC %2 no canal Control)").arg(i + 1).arg(64 + i));
        connect(stsHw, &HwStripButton::clicked, this, [this, i]() { emit stsSelected(i); });
        korgRow2->addWidget(stsHw);
        stsBtns_[static_cast<std::size_t>(i)] = stsHw->button();
    }
    auto* styleChangeHw = makeHw("STYLE CHG", "#ffb300", HwStripButton::Mode::Momentary);
    styleChangeHw->setToolTip("Alterna entre o estilo atual e o anterior");
    connect(styleChangeHw, &HwStripButton::clicked, this, &PadsAuxPanel::styleChangeRequested);
    korgRow2->addWidget(styleChangeHw);
    styleChangeBtn_ = styleChangeHw->button();
    korgLayout->addLayout(korgRow2);

    auxCol->addWidget(korgCard, 0);

    // Fase 11 - VALUE contextual: campos clicaveis selecionam o alvo do VALUE.
    const auto setupField = [this](QLabel* l, const QString& tip) {
        if (!l) return;
        l->setCursor(Qt::PointingHandCursor);
        l->setToolTip(tip);
        l->installEventFilter(this);
    };
    setupField(bpmLabel_, "Clique para o VALUE editar o BPM");
    setupField(balanceLabel_, "Clique para o VALUE editar o BALANCE (STYLE x KBD)");
    setupField(masterLabel_, "Clique para o VALUE editar o MASTER");
    setupField(octaveLabel_, "Clique para o VALUE editar o OCTAVE");
    setupField(transposeLabel_, "Clique para o VALUE editar o TRANSPOSE");
    if (balanceDial_) balanceDial_->installEventFilter(this);
    if (masterDial_) masterDial_->installEventFilter(this);
    if (valueDial_) {
        valueDial_->setEnabled(false); // como no KORG: selecione o campo primeiro
        valueDial_->setToolTip("VALUE: clique em BPM / BALANCE / MASTER / OCT / TR ou num fader do MIXER e gire");
    }
}

void PadsAuxPanel::setBpmValue(int bpm) {
    bpm_ = std::clamp(bpm, 30, 300);
    if (bpmLabel_) bpmLabel_->setText(QString("BPM %1").arg(bpm_));
    if (valueTarget_ == ValueTarget::Bpm && valueDial_ && valueDial_->value() != bpm_) {
        QSignalBlocker b(valueDial_);
        valueDial_->setValue(bpm_);
    }
}

void PadsAuxPanel::setValueDialValue(int value) {
    if (!valueDial_) return;
    QSignalBlocker b(valueDial_);
    valueDial_->setValue(value);
}

QString PadsAuxPanel::valueTargetName() const {
    switch (valueTarget_) {
    case ValueTarget::Bpm: return QStringLiteral("BPM");
    case ValueTarget::Balance: return QStringLiteral("BALANCE");
    case ValueTarget::Master: return QStringLiteral("MASTER");
    case ValueTarget::Octave: return QStringLiteral("OCT");
    case ValueTarget::Transpose: return QStringLiteral("TR");
    case ValueTarget::MixerChannel: return QStringLiteral("MIX CH %1").arg(valueTargetMixerChannel_ + 1);
    default: return QStringLiteral("-");
    }
}

void PadsAuxPanel::setValueTarget(ValueTarget target, int mixerChannel) {
    valueTarget_ = target;
    valueTargetMixerChannel_ = (target == ValueTarget::MixerChannel) ? std::clamp(mixerChannel, 0, 15) : -1;
    const auto setFocusProp = [](QLabel* l, bool on) {
        if (!l) return;
        l->setProperty("valueFocus", on);
        l->style()->unpolish(l);
        l->style()->polish(l);
    };
    setFocusProp(bpmLabel_, target == ValueTarget::Bpm);
    setFocusProp(balanceLabel_, target == ValueTarget::Balance);
    setFocusProp(masterLabel_, target == ValueTarget::Master);
    setFocusProp(octaveLabel_, target == ValueTarget::Octave);
    setFocusProp(transposeLabel_, target == ValueTarget::Transpose);
    if (valueDial_) {
        const bool enabled = target != ValueTarget::None;
        valueDial_->setEnabled(enabled);
        if (enabled) {
            QSignalBlocker b(valueDial_);
            switch (target) {
            case ValueTarget::Bpm:
                valueDial_->setRange(30, 300);
                valueDial_->setSingleStep(1);
                valueDial_->setPageStep(10);
                valueDial_->setValue(std::clamp(bpm_, 30, 300));
                break;
            case ValueTarget::Balance:
                valueDial_->setRange(-64, 64);
                valueDial_->setSingleStep(1);
                valueDial_->setPageStep(8);
                valueDial_->setValue(balanceDial_ ? balanceDial_->value() : 0);
                break;
            case ValueTarget::Master:
                valueDial_->setRange(0, 127);
                valueDial_->setSingleStep(1);
                valueDial_->setPageStep(8);
                valueDial_->setValue(masterDial_ ? masterDial_->value() : 127);
                break;
            case ValueTarget::Octave:
                valueDial_->setRange(-3, 3);
                valueDial_->setSingleStep(1);
                valueDial_->setPageStep(1);
                valueDial_->setValue(octave_);
                break;
            case ValueTarget::Transpose:
                valueDial_->setRange(-12, 12);
                valueDial_->setSingleStep(1);
                valueDial_->setPageStep(2);
                valueDial_->setValue(transpose_);
                break;
            case ValueTarget::MixerChannel:
                valueDial_->setRange(0, 127);
                valueDial_->setSingleStep(1);
                valueDial_->setPageStep(8);
                break;
            default:
                break;
            }
        }
    }
    emit valueTargetChanged(valueTarget_, valueTargetMixerChannel_);
}

bool PadsAuxPanel::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::MouseButtonPress) {
        if (watched == bpmLabel_) { setValueTarget(ValueTarget::Bpm); return true; }
        if (watched == balanceLabel_ || watched == balanceDial_) {
            setValueTarget(ValueTarget::Balance);
            return watched == balanceLabel_;
        }
        if (watched == masterLabel_ || watched == masterDial_) {
            setValueTarget(ValueTarget::Master);
            return watched == masterLabel_;
        }
        if (watched == octaveLabel_) { setValueTarget(ValueTarget::Octave); return true; }
        if (watched == transposeLabel_) { setValueTarget(ValueTarget::Transpose); return true; }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace prosound::ui
