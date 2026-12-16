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
    bpmSpin_->setRange(30, 300);
    bpmSpin_->setValue(120);
    bpmSpin_->setSuffix(" BPM");
    bpmSpin_->setObjectName("lcdBpmSpin");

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
    lcdLayout->addWidget(lcdTopBar);

    // 2) LCD Center Stacked Pages
    lcdStack_ = new QStackedWidget(this);

    kbdSetView_ = new KbdSetView(lcdStack_);
    auto* padView = new PadView(lcdStack_);
    auto* styleBrowser = new BrowserView(
        {"Pop", "Rock", "Ballad", "Dance", "Jazz", "Latin", "Country", "World", "User 1", "User 2"},
        {"Bank 1", "Bank 2", "Bank 3", "Bank 4", "Bank 5", "Bank 6", "Bank 7", "Bank 8",
         "Bank 9", "Bank 10", "Bank 11", "Bank 12", "Bank 13", "Bank 14", "Bank 15", "Bank 16"},
        {"Guitar Pop (120 BPM)", "Soft Ballad (76 BPM)", "80s Pop Rock (124 BPM)", "Acoustic Beat (105 BPM)",
         "Modern Dance (128 BPM)", "Funky Groove (112 BPM)", "Bossa Nova (130 BPM)", "Samba Pagode (98 BPM)",
         "Country Shuffle (118 BPM)", "Slow Waltz (84 BPM)", "Jazz Swing (140 BPM)", "Reggae Roots (82 BPM)",
         "Forro Pé de Serra (136 BPM)", "Sertanejo Univ (115 BPM)", "Bolero Classic (92 BPM)", "Gospel Worship (72 BPM)"},
        "#ef6c00", "#ffcc80", lcdStack_);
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
    lcdStack_->addWidget(styleBrowser);  // 2
    lcdStack_->addWidget(soundBrowser_); // 3
    lcdStack_->addWidget(splitView);     // 4
    lcdStack_->addWidget(audioView_);    // 5
    lcdStack_->addWidget(menuView_);     // 6
    lcdStack_->addWidget(midiPlayerView_); // 7

    connect(kbdSetView_, &KbdSetView::styleBoxClicked, lcdStack_, [this]() { lcdStack_->setCurrentIndex(2); });
    connect(kbdSetView_, &KbdSetView::soundPartClicked, lcdStack_, [this](int) { lcdStack_->setCurrentIndex(3); });
    connect(styleBrowser, &BrowserView::backRequested, lcdStack_, [this]() { lcdStack_->setCurrentIndex(0); });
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
                               std::uint64_t xruns) {
    if (kbdSetView_) {
        const QChar varChar = QChar('A' + (varIdx < 4 ? varIdx : 0));
        kbdSetView_->setClockText(QString("Bar: %1 | Beat: %2 | Var: %3").arg(bar).arg(beat).arg(varChar));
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
    if (watched == lcdStack_ && event->type() == QEvent::MouseButtonPress) {
        if (auto* me = static_cast<QMouseEvent*>(event)) {
            QWidget* hit = lcdStack_->childAt(me->pos());
            qDebug() << "[LcdPanel Click] pos=" << me->pos() << "hit=" << hit
                     << (hit ? hit->objectName() : QStringLiteral("none"));
        }
    }
    return QFrame::eventFilter(watched, event);
}

} // namespace prosound::ui
