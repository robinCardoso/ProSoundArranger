#include "SetStyleImportDialog.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace prosound::ui {

SetStyleImportDialog::SetStyleImportDialog(const QString& setFolderName,
                                           int targetUserIndex,
                                           const QList<core::SetBankInfo>& banks,
                                           QWidget* parent)
    : QDialog(parent)
    , banks_(banks) {
    setWindowTitle(QStringLiteral("Importar Ritmos de .SET — %1").arg(setFolderName));
    setModal(true);
    setMinimumSize(820, 540);
    resize(920, 620);
    setStyleSheet(QStringLiteral(
        "QDialog { background-color: #1c2026; color: #e6e8ec; }"
        "QListWidget { background-color: #14171c; color: #e6e8ec; border: 1px solid #3e4552; }"
        "QPushButton { background-color: #2e333d; color: #e6e8ec; border: 1px solid #3e4552; "
        "border-radius: 4px; padding: 6px 12px; }"
        "QPushButton:hover { background-color: #3a404d; }"));

    auto* root = new QVBoxLayout(this);
    root->setSpacing(10);
    root->setContentsMargins(14, 14, 14, 14);

    auto* topRow = new QHBoxLayout();
    auto* destLbl = new QLabel(QStringLiteral("Destino:"), this);
    destLbl->setStyleSheet(QStringLiteral("font-weight: bold; color: #ffd54f;"));
    targetUserCombo_ = new QComboBox(this);
    for (int u = 1; u <= 10; ++u) {
        targetUserCombo_->addItem(QStringLiteral("U%1 (Ritmos)").arg(u), u - 1);
    }
    if (targetUserIndex >= 0 && targetUserIndex < 10) {
        targetUserCombo_->setCurrentIndex(targetUserIndex);
    }

    auto* statusLbl = new QLabel(QStringLiteral("|   Status inicial: Draft (bloqueado em LiveShow)"), this);
    statusLbl->setStyleSheet(QStringLiteral("font-weight: bold; color: #ffd54f;"));

    topRow->addWidget(destLbl);
    topRow->addWidget(targetUserCombo_);
    topRow->addWidget(statusLbl, 1);
    root->addLayout(topRow);

    auto* columns = new QHBoxLayout();
    auto* leftCol = new QVBoxLayout();
    auto* leftTitle = new QLabel(QStringLiteral("Arquivos .STY no .SET"), this);
    leftTitle->setStyleSheet(QStringLiteral("font-weight: bold; color: #b0bec5;"));
    auto* leftBtns = new QHBoxLayout();
    auto* leftAllBtn = new QPushButton(QStringLiteral("Marcar Todos"), this);
    auto* leftNoneBtn = new QPushButton(QStringLiteral("Desmarcar Todos"), this);
    leftBtns->addWidget(leftAllBtn);
    leftBtns->addWidget(leftNoneBtn);
    bankList_ = new QListWidget(this);
    leftCol->addWidget(leftTitle);
    leftCol->addLayout(leftBtns);
    leftCol->addWidget(bankList_, 1);

    auto* rightCol = new QVBoxLayout();
    auto* rightTitle = new QLabel(QStringLiteral("Ritmo dentro do .STY"), this);
    rightTitle->setStyleSheet(QStringLiteral("font-weight: bold; color: #b0bec5;"));
    auto* rightBtns = new QHBoxLayout();
    auto* rightAllBtn = new QPushButton(QStringLiteral("Marcar Todos"), this);
    auto* rightNoneBtn = new QPushButton(QStringLiteral("Desmarcar Todos"), this);
    rightBtns->addWidget(rightAllBtn);
    rightBtns->addWidget(rightNoneBtn);
    styleList_ = new QListWidget(this);
    rightCol->addWidget(rightTitle);
    rightCol->addLayout(rightBtns);
    rightCol->addWidget(styleList_, 1);

    columns->addLayout(leftCol, 1);
    columns->addLayout(rightCol, 2);
    root->addLayout(columns, 1);

    variationsLabel_ = new QLabel(QStringLiteral("Variações: ---"), this);
    variationsLabel_->setStyleSheet(QStringLiteral("color: #90a4ae; font-size: 11px;"));
    root->addWidget(variationsLabel_);

    for (int i = 0; i < banks_.size(); ++i) {
        const auto& b = banks_[i];
        auto* bItem = new QListWidgetItem(bankList_);

        auto* rowWidget = new QWidget(bankList_);
        auto* rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(6, 2, 4, 2);
        auto* check = new QCheckBox(
            QStringLiteral("%1 (%2)").arg(b.bankName).arg(b.styles.size()), rowWidget);
        check->setChecked(true);
        check->setStyleSheet(QStringLiteral("QCheckBox { color: #e6e8ec; }"));
        rowLayout->addWidget(check);
        rowLayout->addStretch(1);

        auto* slotCombo = new QComboBox(rowWidget);
        slotCombo->setFixedWidth(130);
        const QStringList initCats = core::SetStyleImporter::loadCategoryNames(
            targetUserCombo_ ? targetUserCombo_->currentIndex() : 0);
        for (int s = 0; s < 16; ++s) {
            slotCombo->addItem(QStringLiteral("%1: %2").arg(s + 1).arg(initCats.value(s)), s);
        }
        slotCombo->setCurrentIndex(i % 16);
        rowLayout->addWidget(slotCombo);
        bItem->setSizeHint(QSize(0, 28));
        bankList_->setItemWidget(bItem, rowWidget);

        QList<bool> states;
        states.fill(true, b.styles.size());
        checkedStates_.append(states);
        bankStartSlots_.append(i % 16);
        rowCheckBoxes_.append(check);
        rowSlotCombos_.append(slotCombo);

        connect(check, &QCheckBox::toggled, this, [slotCombo](bool checked) {
            slotCombo->setEnabled(checked);
        });
        connect(slotCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, i](int idx) {
            if (i >= 0 && i < bankStartSlots_.size() && idx >= 0) {
                bankStartSlots_[i] = idx;
            }
        });
    }

    connect(targetUserCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int userIdx) {
        const QStringList cats = core::SetStyleImporter::loadCategoryNames(userIdx);
        for (QComboBox* combo : rowSlotCombos_) {
            if (!combo) continue;
            for (int s = 0; s < 16 && s < combo->count(); ++s) {
                combo->setItemText(s, QStringLiteral("%1: %2").arg(s + 1).arg(cats.value(s)));
            }
        }
    });

    connect(leftAllBtn, &QPushButton::clicked, this, [this]() {
        for (QCheckBox* cb : rowCheckBoxes_) {
            if (cb) cb->setChecked(true);
        }
    });
    connect(leftNoneBtn, &QPushButton::clicked, this, [this]() {
        for (QCheckBox* cb : rowCheckBoxes_) {
            if (cb) cb->setChecked(false);
        }
    });
    connect(rightAllBtn, &QPushButton::clicked, this, [this]() {
        const int row = bankList_->currentRow();
        for (int i = 0; i < styleList_->count(); ++i) {
            styleList_->item(i)->setCheckState(Qt::Checked);
            if (row >= 0 && row < checkedStates_.size() && i < checkedStates_[row].size()) {
                checkedStates_[row][i] = true;
            }
        }
    });
    connect(rightNoneBtn, &QPushButton::clicked, this, [this]() {
        const int row = bankList_->currentRow();
        for (int i = 0; i < styleList_->count(); ++i) {
            styleList_->item(i)->setCheckState(Qt::Unchecked);
            if (row >= 0 && row < checkedStates_.size() && i < checkedStates_[row].size()) {
                checkedStates_[row][i] = false;
            }
        }
    });
    // Inline combos already handle per-row slot selection
    connect(styleList_, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        const int row = bankList_->currentRow();
        const int idx = styleList_->row(item);
        if (row >= 0 && row < checkedStates_.size() && idx >= 0 && idx < checkedStates_[row].size()) {
            checkedStates_[row][idx] = (item->checkState() == Qt::Checked);
        }
    });

    connect(bankList_, &QListWidget::currentRowChanged, this, &SetStyleImportDialog::onBankSelected);
    if (!banks_.isEmpty()) {
        bankList_->setCurrentRow(0);
    }

    auto* buttons = new QHBoxLayout();
    auto* importAllBtn = new QPushButton(QStringLiteral("Importar Todos"), this);
    auto* importBankBtn = new QPushButton(QStringLiteral("Importar Arquivo Atual"), this);
    auto* importSelBtn = new QPushButton(QStringLiteral("Importar Selecionados"), this);
    auto* cancelBtn = new QPushButton(QStringLiteral("Cancelar"), this);

    connect(importAllBtn, &QPushButton::clicked, this, &SetStyleImportDialog::onImportAll);
    connect(importBankBtn, &QPushButton::clicked, this, &SetStyleImportDialog::onImportCurrentBank);
    connect(importSelBtn, &QPushButton::clicked, this, &SetStyleImportDialog::onImportChecked);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);

    buttons->addWidget(importAllBtn);
    buttons->addWidget(importBankBtn);
    buttons->addStretch();
    buttons->addWidget(importSelBtn);
    buttons->addWidget(cancelBtn);
    root->addLayout(buttons);
}

void SetStyleImportDialog::onBankSelected(int row) {
    styleList_->blockSignals(true);
    styleList_->clear();
    if (row < 0 || row >= banks_.size()) {
        styleList_->blockSignals(false);
        if (variationsLabel_) variationsLabel_->setText(QStringLiteral("Variações: ---"));
        return;
    }
    for (int i = 0; i < banks_[row].styles.size(); ++i) {
        const auto& st = banks_[row].styles[i];
        const QString bpmText = (st.bpm > 0) ? QStringLiteral("%1 BPM").arg(st.bpm) : QStringLiteral("BPM: —");
        auto* item = new QListWidgetItem(
            QStringLiteral("%1 — %2").arg(st.styleName, bpmText),
            styleList_);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        const bool isChecked = (row < checkedStates_.size() && i < checkedStates_[row].size())
            ? checkedStates_[row][i]
            : true;
        item->setCheckState(isChecked ? Qt::Checked : Qt::Unchecked);
    }
    styleList_->blockSignals(false);
    if (variationsLabel_) {
        const QString varText = banks_[row].styles.isEmpty()
            ? QStringLiteral("não lidas")
            : banks_[row].styles.first().variationsSummary;
        variationsLabel_->setText(QStringLiteral(
            "Variações: %1 (arquivo %2.STY)")
            .arg(varText, banks_[row].bankName));
    }
}

void SetStyleImportDialog::onImportAll() {
    chosenStyles_.clear();
    chosenBatches_.clear();
    for (int bIdx = 0; bIdx < banks_.size(); ++bIdx) {
        chosenStyles_.append(banks_[bIdx].styles);
        const int slot = (bIdx < bankStartSlots_.size()) ? bankStartSlots_[bIdx] : 0;
        chosenBatches_.append(BankImportBatch{slot, banks_[bIdx].styles});
    }
    accept();
}

void SetStyleImportDialog::onImportCurrentBank() {
    chosenStyles_.clear();
    chosenBatches_.clear();
    const int row = bankList_->currentRow();
    if (row >= 0 && row < banks_.size()) {
        chosenStyles_ = banks_[row].styles;
        const int slot = (row < bankStartSlots_.size()) ? bankStartSlots_[row] : 0;
        chosenBatches_.append(BankImportBatch{slot, banks_[row].styles});
    }
    accept();
}

void SetStyleImportDialog::onImportChecked() {
    chosenStyles_.clear();
    chosenBatches_.clear();
    for (int bIdx = 0; bIdx < banks_.size(); ++bIdx) {
        if (bIdx < rowCheckBoxes_.size() && rowCheckBoxes_[bIdx] && !rowCheckBoxes_[bIdx]->isChecked()) {
            continue;
        }
        QList<core::SetStyleEntry> batchStyles;
        const auto& styles = banks_[bIdx].styles;
        for (int i = 0; i < styles.size(); ++i) {
            const bool checked = (bIdx < checkedStates_.size() && i < checkedStates_[bIdx].size())
                ? checkedStates_[bIdx][i]
                : true;
            if (checked) {
                chosenStyles_.append(styles[i]);
                batchStyles.append(styles[i]);
            }
        }
        if (!batchStyles.isEmpty()) {
            const int slot = (bIdx < bankStartSlots_.size()) ? bankStartSlots_[bIdx] : 0;
            chosenBatches_.append(BankImportBatch{slot, batchStyles});
        }
    }
    accept();
}

} // namespace prosound::ui

namespace prosound::ui {

int SetStyleImportDialog::selectedUserIndex() const {
    return targetUserCombo_ ? targetUserCombo_->currentIndex() : 0;
}

int SetStyleImportDialog::selectedStartSlot() const {
    return bankStartSlots_.isEmpty() ? 0 : bankStartSlots_.first();
}

} // namespace prosound::ui
