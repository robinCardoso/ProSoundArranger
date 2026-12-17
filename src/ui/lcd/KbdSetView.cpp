#include "ui/lcd/KbdSetView.hpp"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <array>

namespace prosound::ui {

KbdSetView::KbdSetView(QWidget* parent) : QWidget(parent) {
    auto* gridLayout = new QHBoxLayout(this);
    gridLayout->setContentsMargins(0, 0, 0, 0);
    gridLayout->setSpacing(6);

    // Left Column: STYLE, P1/P2, KBD
    auto* leftCol = new QVBoxLayout();
    leftCol->setSpacing(6);

    auto* styleBox = new QPushButton(this);
    styleBox->setCursor(Qt::PointingHandCursor);
    styleBox->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    styleBox->setStyleSheet("QPushButton { background-color: #14181f; border: 1px solid #2e3746; border-radius: 4px; text-align: left; } QPushButton:hover { border-color: #ff9800; }");
    auto* styleBoxLayout = new QVBoxLayout(styleBox);
    styleBoxLayout->setContentsMargins(10, 8, 10, 8);
    styleBoxLayout->setSpacing(4);
    styleStateLabel_ = new QLabel("Nenhum ritmo selecionado", styleBox);
    styleStateLabel_->setObjectName(QStringLiteral("lcdStyleName"));
    styleStateLabel_->setStyleSheet("font-size: 16px; font-weight: bold; color: #ff9800; border: none;");
    bankLabel_ = new QLabel("Bank: ---   |   Meter: 4/4", styleBox);
    bankLabel_->setStyleSheet("font-size: 12px; color: #b0bec5; border: none;");

    auto* beatRow = new QHBoxLayout();
    beatRow->setSpacing(6);
    for (int i = 0; i < 4; ++i) {
        auto* bar = new QLabel(styleBox);
        bar->setFixedSize(26, 8);
        bar->setStyleSheet("background-color: #262e3d; border-radius: 2px; border: none;");
        beatBars_[static_cast<std::size_t>(i)] = bar;
        beatRow->addWidget(bar);
    }
    beatRow->addStretch(1);

    clockLabel_ = new QLabel("Bar: 1 | Beat: 1 | Var: A", styleBox);
    clockLabel_->setObjectName(QStringLiteral("lcdClock"));
    clockLabel_->setStyleSheet("font-size: 14px; font-weight: bold; color: #4fc3f7; border: none;");
    styleBoxLayout->addWidget(styleStateLabel_);
    styleBoxLayout->addWidget(bankLabel_);
    styleBoxLayout->addLayout(beatRow);
    styleBoxLayout->addWidget(clockLabel_);
    connect(styleBox, &QPushButton::clicked, this, &KbdSetView::styleBoxClicked);
    leftCol->addWidget(styleBox, 2);

    auto* p1p2Box = new QFrame(this);
    p1p2Box->setStyleSheet("QFrame { background-color: #14181f; border: 1px solid #2e3746; border-radius: 4px; }");
    auto* p1p2Layout = new QHBoxLayout(p1p2Box);
    p1p2Layout->setContentsMargins(10, 6, 10, 6);
    auto* p1Lbl = new QLabel("P1: Select Song", p1p2Box);
    p1Lbl->setStyleSheet("font-size: 12px; color: #4dd0e1; border: none;");
    auto* p2Lbl = new QLabel("P2: Select Song", p1p2Box);
    p2Lbl->setStyleSheet("font-size: 12px; color: #ffd54f; border: none;");
    p1p2Layout->addWidget(p1Lbl);
    p1p2Layout->addStretch(1);
    p1p2Layout->addWidget(p2Lbl);
    leftCol->addWidget(p1p2Box, 1);

    auto* kbdBox = new QFrame(this);
    kbdBox->setStyleSheet("QFrame { background-color: #14181f; border: 1px solid #2e3746; border-radius: 4px; }");
    auto* kbdLayout = new QVBoxLayout(kbdBox);
    kbdLayout->setContentsMargins(10, 6, 10, 6);
    auto* kbdTitle = new QLabel("KBD: Concert1", kbdBox);
    kbdTitle->setStyleSheet("font-size: 13px; font-weight: bold; color: #69f0ae; border: none;");
    auto* kbdSub = new QLabel("Kbd Set Library: Usr-User 1", kbdBox);
    kbdSub->setStyleSheet("font-size: 11px; color: #90a4ae; border: none;");
    kbdLayout->addWidget(kbdTitle);
    kbdLayout->addWidget(kbdSub);
    leftCol->addWidget(kbdBox, 1);

    gridLayout->addLayout(leftCol, 1);

    // Right Column: UP1, UP2, UP3, LOW stacked rows
    auto* rightCol = new QVBoxLayout();
    rightCol->setSpacing(4);
    const std::array<QString, 4> partTags = {"UP1", "UP2", "UP3", "LOW"};
    const std::array<QString, 4> partSounds = {"PadPiano", "Dark Pad", "Real Strings 2", "Movie Strings 1"};
    for (int i = 0; i < 4; ++i) {
        auto* rowFrame = new QPushButton(this);
        rowFrame->setCursor(Qt::PointingHandCursor);
        rowFrame->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        rowFrame->setStyleSheet("QPushButton { background-color: #14181f; border: 1px solid #2e3746; border-radius: 4px; text-align: left; } QPushButton:hover { border-color: #69f0ae; }");
        auto* rowLayout = new QHBoxLayout(rowFrame);
        rowLayout->setContentsMargins(10, 4, 8, 4);
        auto* soundLbl = new QLabel(partSounds[i], rowFrame);
        partSoundLabels_[static_cast<std::size_t>(i)] = soundLbl;
        soundLbl->setAttribute(Qt::WA_TransparentForMouseEvents);
        soundLbl->setStyleSheet(QString("font-size: 14px; font-weight: bold; color: %1; border: none;")
            .arg(i == 0 ? "#69f0ae" : "#eceff1"));
        auto* tagBtn = new QPushButton(partTags[i], rowFrame);
        tagBtn->setCheckable(true);
        tagBtn->setChecked(i == 0);
        tagBtn->setFixedWidth(48);
        tagBtn->setStyleSheet("QPushButton { background-color: #263238; border: 1px solid #37474f; border-radius: 3px; font-size: 11px; padding: 4px; color: #cfd8dc; } QPushButton:checked { background-color: #2e7d32; border-color: #66bb6a; color: #ffffff; }");
        rowLayout->addWidget(soundLbl, 1);
        rowLayout->addWidget(tagBtn);
        rightCol->addWidget(rowFrame, 1);
        connect(rowFrame, &QPushButton::clicked, this, [this, i]() { emit soundPartClicked(i); });
    }
    gridLayout->addLayout(rightCol, 1);
}

void KbdSetView::setStyleStateText(const QString& text) {
    if (styleStateLabel_) {
        styleStateLabel_->setText(text);
    }
}

void KbdSetView::setClockText(const QString& text) {
    if (clockLabel_) {
        clockLabel_->setText(text);
    }
}

void KbdSetView::setSoundPartName(int partIndex, const QString& name) {
    if (partIndex >= 0 && partIndex < 4 && partSoundLabels_[static_cast<std::size_t>(partIndex)]) {
        partSoundLabels_[static_cast<std::size_t>(partIndex)]->setText(name);
    }
}

} // namespace prosound::ui

namespace prosound::ui {

void KbdSetView::setBankAndMeterText(const QString& bankName, const QString& meterText) {
    if (bankLabel_) {
        bankLabel_->setText(QStringLiteral("Bank: %1   |   Meter: %2").arg(bankName, meterText));
    }
}

void KbdSetView::setBeatIndicator(int beat1To4, int beatsPerBar) {
    const int count = std::clamp(beatsPerBar, 1, 4);
    for (int i = 0; i < 4; ++i) {
        auto* bar = beatBars_[static_cast<std::size_t>(i)];
        if (!bar) continue;
        bar->setVisible(i < count);
        const bool active = (beat1To4 == i + 1);
        const char* color = active ? (i == 0 ? "#ff9800" : "#4fc3f7") : "#262e3d";
        bar->setStyleSheet(
            QStringLiteral("background-color: %1; border-radius: 2px; border: none;").arg(color));
    }
}

void KbdSetView::setClockProgress(int bar, int totalBars, int beat, const QString& varLabel) {
    if (clockLabel_) {
        clockLabel_->setText(
            QStringLiteral("Bar: %1 / %2  |  Beat: %3  |  Var: %4")
                .arg(bar)
                .arg(std::max(1, totalBars))
                .arg(beat)
                .arg(varLabel));
    }
}

} // namespace prosound::ui
