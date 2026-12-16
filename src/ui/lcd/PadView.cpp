#include "ui/lcd/PadView.hpp"
#include "ui/widgets/ChannelStrip.hpp"

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <array>

namespace prosound::ui {

PadView::PadView(QWidget* parent) : QWidget(parent) {
    auto* padViewLayout = new QVBoxLayout(this);
    padViewLayout->setContentsMargins(4, 4, 4, 4);
    padViewLayout->setSpacing(6);

    auto* padSubBar = new QHBoxLayout();
    auto* padSubGroup = new QButtonGroup(this);
    padSubGroup->setExclusive(true);
    auto* padMixerTab = new QPushButton("Pad Mixer", this);
    padMixerTab->setCheckable(true);
    padMixerTab->setChecked(true);
    auto* padBankTab = new QPushButton("Pad Bank", this);
    padBankTab->setCheckable(true);
    for (auto* b : {padMixerTab, padBankTab}) {
        b->setStyleSheet("QPushButton { background-color: #1c222b; border: 1px solid #2e3746; border-radius: 3px; font-size: 11px; padding: 4px 10px; color: #b0bec5; } QPushButton:checked { background-color: #ef6c00; color: #ffffff; border-color: #ffb74d; }");
        padSubGroup->addButton(b);
        padSubBar->addWidget(b);
    }
    padSubBar->addStretch(1);
    auto* stopPadsBtn = new QPushButton("Stop All Pads", this);
    stopPadsBtn->setStyleSheet("QPushButton { background-color: #3a1f1f; border: 1px solid #8e3a3a; border-radius: 3px; font-size: 11px; padding: 4px 10px; color: #ffcdd2; }");
    padSubBar->addWidget(stopPadsBtn);
    padViewLayout->addLayout(padSubBar);

    auto* padSubStack = new QStackedWidget(this);

    // Sub-menu 1: Pad Mixer (2 pages of 8 pads)
    auto* padMixerWidget = new QWidget(padSubStack);
    auto* padMixerMainLayout = new QVBoxLayout(padMixerWidget);
    padMixerMainLayout->setContentsMargins(0, 0, 0, 0);
    padMixerMainLayout->setSpacing(4);

    auto* padPageBar = new QHBoxLayout();
    padPageBar->setSpacing(6);
    auto* padPageGroup = new QButtonGroup(padMixerWidget);
    padPageGroup->setExclusive(true);
    auto* padPage1Btn = new QPushButton("Pads 1–8", padMixerWidget);
    auto* padPage2Btn = new QPushButton("Pads 9–16", padMixerWidget);
    padPage1Btn->setCheckable(true);
    padPage1Btn->setChecked(true);
    padPage2Btn->setCheckable(true);
    for (auto* pb : {padPage1Btn, padPage2Btn}) {
        pb->setStyleSheet("QPushButton { background-color: #1c222b; border: 1px solid #2e3746; border-radius: 3px; font-size: 10px; padding: 3px 10px; color: #b0bec5; } QPushButton:checked { background-color: #1976d2; color: #ffffff; border-color: #42a5f5; }");
        padPageGroup->addButton(pb);
        padPageBar->addWidget(pb);
    }
    padPageBar->addStretch(1);
    padMixerMainLayout->addLayout(padPageBar);

    auto* padPagesStack = new QStackedWidget(padMixerWidget);
    const std::array<QString, 16> padInstNames = {
        "Shaker Loop", "Tambourine", "Guitar Strum", "Arp Synth",
        "Conga Pattern", "Bongo Groove", "Cabasa", "Claps",
        "Brass Hit", "Strings Swell", "Piano Arp", "Bass Riff",
        "Wind Chimes", "Crash FX", "Vinyl Scratch", "Sub Drop"
    };
    for (int p = 0; p < 2; ++p) {
        auto* pageW = new QWidget(padPagesStack);
        auto* pageL = new QVBoxLayout(pageW);
        pageL->setContentsMargins(0, 0, 0, 0);
        pageL->setSpacing(3);
        for (int i = 0; i < 8; ++i) {
            const int padIdx = p * 8 + i;
            pageL->addWidget(new ChannelStrip(QString("PAD %1").arg(padIdx + 1), padInstNames[padIdx], "#ffcc80", true, pageW));
        }
        padPagesStack->addWidget(pageW);
    }
    connect(padPage1Btn, &QPushButton::clicked, padPagesStack, [padPagesStack]() { padPagesStack->setCurrentIndex(0); });
    connect(padPage2Btn, &QPushButton::clicked, padPagesStack, [padPagesStack]() { padPagesStack->setCurrentIndex(1); });

    padMixerMainLayout->addWidget(padPagesStack, 1);
    padSubStack->addWidget(padMixerWidget);

    // Sub-menu 2: Pad Bank (User 1-10 | Bank 1-8, Part 1/2, Bank 9-16 | Actions)
    auto* padBankWidget = new QWidget(padSubStack);
    auto* padBankMain = new QVBoxLayout(padBankWidget);
    padBankMain->setContentsMargins(0, 0, 0, 0);
    padBankMain->setSpacing(6);

    auto* userRow = new QHBoxLayout();
    userRow->setSpacing(3);
    auto* userGroup = new QButtonGroup(padBankWidget);
    userGroup->setExclusive(true);
    for (int u = 1; u <= 10; ++u) {
        auto* uBtn = new QPushButton(QString("U%1").arg(u), padBankWidget);
        uBtn->setCheckable(true);
        uBtn->setChecked(u == 1);
        uBtn->setToolTip(QString("User %1").arg(u));
        uBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        uBtn->setStyleSheet("QPushButton { background-color: #1c222b; border: 1px solid #2e3746; border-radius: 3px; font-size: 10px; font-weight: bold; padding: 4px 2px; color: #b0bec5; } QPushButton:checked { background-color: #ef6c00; color: #ffffff; border-color: #ffb74d; }");
        userGroup->addButton(uBtn, u);
        userRow->addWidget(uBtn);
    }
    padBankMain->addLayout(userRow);

    auto* bankCenterRow = new QHBoxLayout();
    bankCenterRow->setSpacing(6);
    auto* leftBanksCol = new QVBoxLayout();
    leftBanksCol->setSpacing(3);
    auto* rightBanksCol = new QVBoxLayout();
    rightBanksCol->setSpacing(3);
    auto* padBankGroup = new QButtonGroup(padBankWidget);
    padBankGroup->setExclusive(true);

    for (int b = 1; b <= 16; ++b) {
        auto* bBtn = new QPushButton(QString("Bank %1").arg(b), padBankWidget);
        bBtn->setCheckable(true);
        bBtn->setChecked(b == 1);
        bBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        bBtn->setStyleSheet("QPushButton { background-color: #141d26; border: 1px solid #2e3f52; border-radius: 4px; font-size: 11px; font-weight: bold; color: #ffcc80; padding: 3px 6px; text-align: left; } QPushButton:checked { background-color: #1976d2; border-color: #42a5f5; color: #ffffff; }");
        padBankGroup->addButton(bBtn, b);
        if (b <= 8) {
            leftBanksCol->addWidget(bBtn);
        } else {
            rightBanksCol->addWidget(bBtn);
        }
    }

    auto* centerPadsFrame = new QFrame(padBankWidget);
    centerPadsFrame->setStyleSheet("QFrame { background-color: #14181f; border: 1px solid #262e3d; border-radius: 6px; }");
    auto* centerPadsLayout = new QVBoxLayout(centerPadsFrame);
    centerPadsLayout->setContentsMargins(6, 6, 6, 6);
    centerPadsLayout->setSpacing(4);

    auto* partBar = new QHBoxLayout();
    partBar->setSpacing(4);
    auto* partGroup = new QButtonGroup(centerPadsFrame);
    partGroup->setExclusive(true);
    auto* part1Btn = new QPushButton("Part 1 (1–8)", centerPadsFrame);
    auto* part2Btn = new QPushButton("Part 2 (9–16)", centerPadsFrame);
    part1Btn->setCheckable(true);
    part1Btn->setChecked(true);
    part2Btn->setCheckable(true);
    for (auto* pb : {part1Btn, part2Btn}) {
        pb->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        pb->setStyleSheet("QPushButton { background-color: #1c222b; border: 1px solid #2e3746; border-radius: 3px; font-size: 10px; font-weight: bold; padding: 3px 6px; color: #b0bec5; } QPushButton:checked { background-color: #ef6c00; color: #ffffff; border-color: #ffb74d; }");
        partGroup->addButton(pb);
        partBar->addWidget(pb);
    }
    centerPadsLayout->addLayout(partBar);

    auto* centerPadsStack = new QStackedWidget(centerPadsFrame);
    for (int p = 0; p < 2; ++p) {
        auto* pageW = new QWidget(centerPadsStack);
        auto* pageL = new QVBoxLayout(pageW);
        pageL->setContentsMargins(0, 0, 0, 0);
        pageL->setSpacing(3);
        for (int i = 0; i < 8; ++i) {
            const int padIdx = p * 8 + i;
            auto* pSlot = new QPushButton(QString("Pad %1 — %2").arg(padIdx + 1).arg(padInstNames[padIdx]), pageW);
            pSlot->setCheckable(true);
            pSlot->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            pSlot->setStyleSheet("QPushButton { background-color: #241b12; border: 1px solid #5c4028; border-radius: 4px; font-size: 11px; font-weight: bold; color: #ffcc80; padding: 2px 8px; text-align: left; } QPushButton:checked { background-color: #ef6c00; border-color: #ffb74d; color: #ffffff; }");
            pageL->addWidget(pSlot);
        }
        centerPadsStack->addWidget(pageW);
    }
    connect(part1Btn, &QPushButton::clicked, centerPadsStack, [centerPadsStack]() { centerPadsStack->setCurrentIndex(0); });
    connect(part2Btn, &QPushButton::clicked, centerPadsStack, [centerPadsStack]() { centerPadsStack->setCurrentIndex(1); });
    centerPadsLayout->addWidget(centerPadsStack, 1);

    bankCenterRow->addLayout(leftBanksCol, 1);
    bankCenterRow->addWidget(centerPadsFrame, 3);
    bankCenterRow->addLayout(rightBanksCol, 1);
    padBankMain->addLayout(bankCenterRow, 1);

    auto* bankActionsRow = new QHBoxLayout();
    bankActionsRow->setSpacing(6);
    for (const QString& act : {"Criar", "Editar", "Renomear", "Excluir", "Salvar"}) {
        auto* actBtn = new QPushButton(act, padBankWidget);
        actBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        actBtn->setStyleSheet("QPushButton { background-color: #23262d; border: 1px solid #3e4552; border-radius: 4px; font-size: 11px; font-weight: bold; padding: 5px; color: #e6e8ec; } QPushButton:hover { background-color: #323741; }");
        bankActionsRow->addWidget(actBtn);
    }
    padBankMain->addLayout(bankActionsRow);
    padSubStack->addWidget(padBankWidget);

    connect(padMixerTab, &QPushButton::clicked, padSubStack, [padSubStack]() { padSubStack->setCurrentIndex(0); });
    connect(padBankTab, &QPushButton::clicked, padSubStack, [padSubStack]() { padSubStack->setCurrentIndex(1); });

    padViewLayout->addWidget(padSubStack, 1);
}

} // namespace prosound::ui
