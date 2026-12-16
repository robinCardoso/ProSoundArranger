#include "ui/lcd/SplitView.hpp"
#include "ui/SplitWidgets.hpp"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QPushButton>
#include <QVBoxLayout>
#include <array>
#include <utility>

namespace prosound::ui {

SplitView::SplitView(QWidget* parent) : QWidget(parent) {
    auto* splitLayout = new QVBoxLayout(this);
    splitLayout->setContentsMargins(6, 6, 6, 6);
    splitLayout->setSpacing(6);

    // 1) Top: 5 Presets
    auto* splitPresetRow = new QHBoxLayout();
    splitPresetRow->setSpacing(4);
    auto* splitPresetGroup = new QButtonGroup(this);
    splitPresetGroup->setExclusive(true);
    const std::array<QString, 5> splitPresetNames = {
        "Preset 1: Split F#3", "Preset 2: Full Piano", "Preset 3: Lower + UP",
        "Preset 4: 3-Layer", "Preset 5: User"
    };
    for (int i = 0; i < 5; ++i) {
        auto* pBtn = new QPushButton(splitPresetNames[i], this);
        pBtn->setCheckable(true);
        pBtn->setChecked(i == 0);
        pBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        pBtn->setStyleSheet("QPushButton { background-color: #1c222b; border: 1px solid #2e3746; border-radius: 3px; font-size: 10px; font-weight: bold; padding: 4px 4px; color: #b0bec5; } QPushButton:checked { background-color: #ef6c00; color: #ffffff; border-color: #ffb74d; }");
        splitPresetGroup->addButton(pBtn, i);
        splitPresetRow->addWidget(pBtn);
    }
    splitLayout->addLayout(splitPresetRow);

    // 2) 88-Key Piano Roll
    auto* piano88 = new Piano88Widget(this);
    splitLayout->addWidget(piano88);

    // 3) Center: 5 Colored Parts + 5 Draggable Range Bars
    auto* splitZones = new std::array<SplitZone, 5>{{
        {"ACCOMP",  QColor("#ff9800"), 21, 54, true},
        {"LOWER",   QColor("#ba68c8"), 21, 54, true},
        {"VOICE 1", QColor("#69f0ae"), 55, 108, true},
        {"VOICE 2", QColor("#4fc3f7"), 55, 108, true},
        {"VOICE 3", QColor("#ffd54f"), 60, 108, true}
    }};
    piano88->setZones(*splitZones);

    auto* splitCenterRow = new QHBoxLayout();
    splitCenterRow->setSpacing(8);
    auto* partLabelsCol = new QVBoxLayout();
    partLabelsCol->setSpacing(4);
    auto* rangeBarsCol = new QVBoxLayout();
    rangeBarsCol->setSpacing(4);

    std::array<RangeBarWidget*, 5> rangeBars{};
    for (int z = 0; z < 5; ++z) {
        auto* partBtn = new QPushButton((*splitZones)[z].name, this);
        partBtn->setCheckable(true);
        partBtn->setChecked(true);
        partBtn->setFixedWidth(78);
        partBtn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
        partBtn->setStyleSheet(QString("QPushButton { background-color: #14181f; border: 1px solid #2e3746; border-radius: 4px; font-size: 10px; font-weight: bold; color: #78909c; } QPushButton:checked { border-color: %1; color: %1; background-color: #1a212b; }")
            .arg((*splitZones)[z].color.name()));
        partLabelsCol->addWidget(partBtn);

        rangeBars[z] = new RangeBarWidget((*splitZones)[z].color, (*splitZones)[z].minNote, (*splitZones)[z].maxNote, this);
        rangeBarsCol->addWidget(rangeBars[z]);

        connect(partBtn, &QPushButton::toggled, this, [splitZones, piano88, z](bool on) {
            (*splitZones)[z].enabled = on;
            piano88->setZones(*splitZones);
        });
        connect(rangeBars[z], &RangeBarWidget::rangeChanged, this, [splitZones, piano88, z](int minN, int maxN) {
            (*splitZones)[z].minNote = minN;
            (*splitZones)[z].maxNote = maxN;
            piano88->setZones(*splitZones);
        });
    }
    splitCenterRow->addLayout(partLabelsCol);
    splitCenterRow->addLayout(rangeBarsCol, 1);
    splitLayout->addLayout(splitCenterRow, 1);

    // 4) Bottom: Salvar, Reset, Voltar
    auto* splitActionsRow = new QHBoxLayout();
    splitActionsRow->setSpacing(6);
    auto* saveSplitBtn = new QPushButton("Salvar", this);
    auto* resetSplitBtn = new QPushButton("Reset", this);
    auto* backFromSplitBtn = new QPushButton("Voltar", this);
    for (auto* b : {saveSplitBtn, resetSplitBtn}) {
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        b->setStyleSheet("QPushButton { background-color: #23262d; border: 1px solid #3e4552; border-radius: 4px; font-size: 11px; font-weight: bold; padding: 5px; color: #e6e8ec; }");
    }
    backFromSplitBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    backFromSplitBtn->setStyleSheet("QPushButton { background-color: #1976d2; border: 1px solid #42a5f5; border-radius: 4px; font-size: 11px; font-weight: bold; padding: 5px; color: #ffffff; }");

    connect(resetSplitBtn, &QPushButton::clicked, this, [splitZones, rangeBars, piano88]() {
        const std::array<std::pair<int, int>, 5> defaults = {{{21, 54}, {21, 54}, {55, 108}, {55, 108}, {60, 108}}};
        for (int z = 0; z < 5; ++z) {
            (*splitZones)[z].minNote = defaults[z].first;
            (*splitZones)[z].maxNote = defaults[z].second;
            rangeBars[z]->setRange(defaults[z].first, defaults[z].second);
        }
        piano88->setZones(*splitZones);
    });
    connect(backFromSplitBtn, &QPushButton::clicked, this, &SplitView::backRequested);

    splitActionsRow->addWidget(saveSplitBtn);
    splitActionsRow->addWidget(resetSplitBtn);
    splitActionsRow->addWidget(backFromSplitBtn);
    splitLayout->addLayout(splitActionsRow);
}

} // namespace prosound::ui
