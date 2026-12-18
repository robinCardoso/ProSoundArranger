#include "ui/widgets/RegistrationBar.hpp"

#include <QButtonGroup>
#include <QDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QVariant>
#include <QVBoxLayout>

namespace prosound::ui {

RegistrationBar::RegistrationBar(QWidget* lcdReference, QWidget* parent) : QFrame(parent) {
    setObjectName("panelCard");
    auto* regLayout = new QHBoxLayout(this);
    regLayout->setContentsMargins(8, 8, 8, 8);
    regLayout->setSpacing(4);

    auto makeRegButton = [this, &regLayout](const QString& text, const QString& ledColor, bool checkable = false) {
        auto* container = new QWidget(this);
        container->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        auto* col = new QVBoxLayout(container);
        col->setContentsMargins(0, 0, 0, 0);
        col->setSpacing(3);

        auto* lbl = new QLabel(text, container);
        lbl->setAlignment(Qt::AlignCenter);
        lbl->setObjectName("regBarLabel");
        lbl->setMinimumWidth(lbl->sizeHint().width() + 6);

        auto* btn = new QPushButton("", container);
        btn->setCheckable(checkable);
        btn->setMinimumHeight(28);
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        btn->setObjectName("hwRegBtn");

        auto* ledLayout = new QHBoxLayout(btn);
        ledLayout->setContentsMargins(6, 0, 6, 0);
        auto* led = new QFrame(btn);
        led->setFixedHeight(4);
        led->setAttribute(Qt::WA_TransparentForMouseEvents);
        led->setObjectName("hwLed");
        QString ledRole = QStringLiteral("ice");
        if (ledColor == QLatin1String("#4fc3f7")) ledRole = QStringLiteral("sky");
        else if (ledColor == QLatin1String("#29b6f6")) ledRole = QStringLiteral("blue");
        else if (ledColor == QLatin1String("#ef5350")) ledRole = QStringLiteral("red");
        led->setProperty("ledRole", ledRole);
        auto updateLed = [led](bool on) {
            led->setProperty("ledOn", on);
            led->style()->unpolish(led);
            led->style()->polish(led);
        };
        updateLed(false);
        if (checkable) {
            connect(btn, &QPushButton::toggled, btn, updateLed);
        } else {
            connect(btn, &QPushButton::pressed, btn, [updateLed]() { updateLed(true); });
            connect(btn, &QPushButton::released, btn, [updateLed]() { updateLed(false); });
        }
        ledLayout->addWidget(led);

        col->addWidget(lbl);
        col->addWidget(btn);
        regLayout->addWidget(container);
        return btn;
    };

    auto* bankBtn = makeRegButton("BANK", "#90caf9", false);
    connect(bankBtn, &QPushButton::clicked, this, [this, lcdReference]() {
        QDialog dlg(this);
        dlg.setWindowTitle("Registration Bank");
        dlg.setObjectName("regBankDialog");
        if (lcdReference) {
            dlg.resize(static_cast<int>(lcdReference->width() * 0.9), static_cast<int>(lcdReference->height() * 0.9));
        } else {
            dlg.resize(620, 420);
        }
        auto* layout = new QVBoxLayout(&dlg);
        layout->setContentsMargins(16, 16, 16, 16);
        layout->setSpacing(12);

        auto* bankGrid = new QGridLayout();
        bankGrid->setSpacing(10);
        auto* bankGroup = new QButtonGroup(&dlg);
        bankGroup->setExclusive(true);
        for (int i = 0; i < 10; ++i) {
            const int row = i % 5;
            const int col = i / 5;
            auto* bBtn = new QPushButton(QString("Bank %1").arg(i + 1), &dlg);
            bBtn->setCheckable(true);
            bBtn->setChecked(i == currentBank_);
            bBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            bBtn->setObjectName("regBankSlotBtn");
            bankGroup->addButton(bBtn, i + 1);
            connect(bBtn, &QPushButton::clicked, this, [this, i]() {
                currentBank_ = i;
                emit bankChanged(i);
            });
            bankGrid->addWidget(bBtn, row, col);
        }
        layout->addLayout(bankGrid, 1);

        auto* actionsRow = new QHBoxLayout();
        actionsRow->setSpacing(8);
        auto* saveBtn = new QPushButton("Salvar", &dlg);
        auto* renameBtn = new QPushButton("Renomear", &dlg);
        auto* deleteBtn = new QPushButton("Excluir", &dlg);
        auto* closeBtn = new QPushButton("Fechar", &dlg);
        connect(saveBtn, &QPushButton::clicked, this, &RegistrationBar::saveRequested);
        connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
        renameBtn->setEnabled(false);
        deleteBtn->setEnabled(false);
        renameBtn->setToolTip("Em breve");
        deleteBtn->setToolTip("Em breve");
        actionsRow->addWidget(saveBtn);
        actionsRow->addWidget(renameBtn);
        actionsRow->addWidget(deleteBtn);
        actionsRow->addStretch(1);
        actionsRow->addWidget(closeBtn);
        layout->addLayout(actionsRow);

        dlg.exec();
    });

    memoryBtn_ = makeRegButton("MEMORY", "#ef5350", true);
    connect(memoryBtn_, &QPushButton::toggled, this, &RegistrationBar::memoryToggled);

    auto* regGroup = new QButtonGroup(this);
    regGroup->setExclusive(true);
    for (int i = 1; i <= 10; ++i) {
        auto* slotBtn = makeRegButton(QString::number(i), "#29b6f6", true);
        slotBtns_[static_cast<std::size_t>(i - 1)] = slotBtn;
        regGroup->addButton(slotBtn, i);
        connect(slotBtn, &QPushButton::clicked, this, [this, i]() {
            selectedSlot_ = i - 1;
            emit slotTriggered(i - 1);
        });
    }

    freezeBtn_ = makeRegButton("FREEZE", "#4fc3f7", true);
    connect(freezeBtn_, &QPushButton::toggled, this, &RegistrationBar::freezeToggled);
}

void RegistrationBar::setCurrentBank(int bank0To9) {
    currentBank_ = (bank0To9 < 0) ? 0 : (bank0To9 > 9 ? 9 : bank0To9);
}

void RegistrationBar::setMemoryArmed(bool armed) {
    if (!memoryBtn_) return;
    memoryBtn_->blockSignals(true);
    memoryBtn_->setChecked(armed);
    memoryBtn_->blockSignals(false);
}

bool RegistrationBar::memoryArmed() const noexcept {
    return memoryBtn_ && memoryBtn_->isChecked();
}

void RegistrationBar::setFreeze(bool frozen) {
    if (!freezeBtn_) return;
    freezeBtn_->blockSignals(true);
    freezeBtn_->setChecked(frozen);
    freezeBtn_->blockSignals(false);
}

bool RegistrationBar::freezeEnabled() const noexcept {
    return freezeBtn_ && freezeBtn_->isChecked();
}

void RegistrationBar::selectSlot(int slot0To9) {
    if (slot0To9 < 0 || slot0To9 > 9) return;
    selectedSlot_ = slot0To9;
    if (QPushButton* b = slotBtns_[static_cast<std::size_t>(slot0To9)]) {
        b->blockSignals(true);
        b->setChecked(true);
        b->blockSignals(false);
    }
}

QPushButton* RegistrationBar::slotButton(int slot0To9) const {
    if (slot0To9 < 0 || slot0To9 > 9) return nullptr;
    return slotBtns_[static_cast<std::size_t>(slot0To9)];
}

} // namespace prosound::ui
