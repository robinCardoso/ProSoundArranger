#include "ui/lcd/BrowserView.hpp"

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <algorithm>

namespace prosound::ui {

BrowserView::BrowserView(const QStringList& topTabs,
                         const QStringList& sideNames16,
                         const QStringList& initialItems,
                         const QString& accentColor,
                         const QString& bankTextColor,
                         QWidget* parent)
    : QWidget(parent), allItems_(initialItems) {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(4, 4, 4, 4);
    mainLayout->setSpacing(6);

    targetContextLabel_ = new QLabel("Destino: Geral", this);
    targetContextLabel_->setObjectName("browserContextLabel");
    mainLayout->addWidget(targetContextLabel_);

    // Top: 10 Tabs (e.g. U1..U10 or Style Categories)
    auto* catRow = new QHBoxLayout();
    catRow->setSpacing(3);
    auto* catGroup = new QButtonGroup(this);
    catGroup->setExclusive(true);
    for (int i = 0; i < topTabs.size(); ++i) {
        auto* cBtn = new QPushButton(topTabs[i], this);
        cBtn->setCheckable(true);
        cBtn->setChecked(i == 0);
        cBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        cBtn->setStyleSheet(QString(
            "QPushButton { background-color: #1c222b; border: 1px solid #2e3746; border-radius: 3px; font-size: 10px; font-weight: bold; padding: 4px 2px; color: #b0bec5; }"
            "QPushButton:checked { background-color: %1; color: #ffffff; border-color: %1; }"
            "QPushButton:disabled { background-color: #10141a; border-color: #1e2731; color: #586069; }").arg(accentColor));
        catGroup->addButton(cBtn, i);
        catButtons_.append(cBtn);
        catRow->addWidget(cBtn);
        connect(cBtn, &QPushButton::clicked, this, [this, i]() {
            currentCategory_ = i;
            currentPage_ = 0;
            emit categorySelected(currentCategory_);
        });
    }
    mainLayout->addLayout(catRow);

    // Center: 8 left | 8-slot paginated list (< 1 2 3 4 >) | 8 right
    auto* centerRow = new QHBoxLayout();
    centerRow->setSpacing(6);

    auto* leftBanks = new QVBoxLayout();
    leftBanks->setSpacing(3);
    auto* rightBanks = new QVBoxLayout();
    rightBanks->setSpacing(3);
    auto* bankGroup = new QButtonGroup(this);
    bankGroup->setExclusive(true);

    for (int b = 0; b < 16; ++b) {
        const QString bName = b < sideNames16.size() ? sideNames16[b] : QString("Bank %1").arg(b + 1);
        auto* bBtn = new QPushButton(bName, this);
        bBtn->setCheckable(true);
        bBtn->setChecked(b == 0);
        bBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        bBtn->setStyleSheet(QString(
            "QPushButton { background-color: #141d26; border: 1px solid #2e3f52; border-radius: 4px; font-size: 11px; font-weight: bold; color: %1; padding: 3px 6px; text-align: left; }"
            "QPushButton:checked { background-color: #1976d2; border-color: #42a5f5; color: #ffffff; }"
            "QPushButton:disabled { background-color: #10141a; border-color: #1e2731; color: #586069; }").arg(bankTextColor));
        bankGroup->addButton(bBtn, b);
        bankButtons_[static_cast<std::size_t>(b)] = bBtn;
        connect(bBtn, &QPushButton::clicked, this, [this, b]() {
            currentBank_ = b;
            currentPage_ = 0;
            emit bankSelected(currentBank_);
        });
        if (b < 8) {
            leftBanks->addWidget(bBtn);
        } else {
            rightBanks->addWidget(bBtn);
        }
    }

    auto* centerFrame = new QFrame(this);
    centerFrame->setStyleSheet("QFrame { background-color: #14181f; border: 1px solid #262e3d; border-radius: 6px; }");
    auto* centerLayout = new QVBoxLayout(centerFrame);
    centerLayout->setContentsMargins(6, 6, 6, 6);
    centerLayout->setSpacing(4);

    // Compact Pagination Bar: <  1  2  3  4  >  (Page X/Y)
    auto* partBar = new QHBoxLayout();
    partBar->setSpacing(3);
    const QString pageBtnStyle = QString(
        "QPushButton { background-color: #1c222b; border: 1px solid #2e3746; border-radius: 3px; font-size: 10px; font-weight: bold; padding: 2px 6px; color: #b0bec5; min-width: 22px; }"
        "QPushButton:checked { background-color: %1; color: #ffffff; border-color: %1; }"
        "QPushButton:disabled { background-color: #10141a; border-color: #1e2731; color: #4a525c; }").arg(accentColor);

    auto* prevBtn = new QPushButton("<", centerFrame);
    prevBtn->setStyleSheet(pageBtnStyle);
    partBar->addWidget(prevBtn);

    for (int p = 0; p < 4; ++p) {
        pageButtons_[p] = new QPushButton(QString::number(p + 1), centerFrame);
        pageButtons_[p]->setCheckable(true);
        pageButtons_[p]->setStyleSheet(pageBtnStyle);
        partBar->addWidget(pageButtons_[p]);
        connect(pageButtons_[p], &QPushButton::clicked, this, [this, p]() {
            const int windowStart = (currentPage_ / 4) * 4;
            currentPage_ = windowStart + p;
            updatePageDisplay();
        });
    }

    auto* nextBtn = new QPushButton(">", centerFrame);
    nextBtn->setStyleSheet(pageBtnStyle);
    partBar->addWidget(nextBtn);

    partBar->addStretch(1);
    pageInfoLabel_ = new QLabel("1/1", centerFrame);
    pageInfoLabel_->setStyleSheet("font-size: 10px; color: #90a4ae; border: none;");
    partBar->addWidget(pageInfoLabel_);
    centerLayout->addLayout(partBar);

    connect(prevBtn, &QPushButton::clicked, this, [this]() {
        if (currentPage_ > 0) {
            --currentPage_;
            updatePageDisplay();
        }
    });
    connect(nextBtn, &QPushButton::clicked, this, [this]() {
        const int totalPages = std::max(1, (static_cast<int>(allItems_.size()) + 7) / 8);
        if (currentPage_ + 1 < totalPages) {
            ++currentPage_;
            updatePageDisplay();
        }
    });

    // 8 visible slots per page
    auto* slotGroup = new QButtonGroup(centerFrame);
    slotGroup->setExclusive(true);
    for (int i = 0; i < 8; ++i) {
        auto* sSlot = new QPushButton(centerFrame);
        sSlot->setCheckable(true);
        sSlot->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        sSlot->setStyleSheet(QString(
            "QPushButton { background-color: #141d26; border: 1px solid #2e3f52; border-radius: 4px; font-size: 11px; font-weight: bold; color: %1; padding: 2px 8px; text-align: left; }"
            "QPushButton:checked { background-color: %2; border-color: %2; color: #ffffff; }"
            "QPushButton:disabled { background-color: #10141a; border-color: #1e2731; color: #4a525c; }").arg(bankTextColor, accentColor));
        slotButtons_[i] = sSlot;
        slotGroup->addButton(sSlot, i);
        centerLayout->addWidget(sSlot);
        connect(sSlot, &QPushButton::clicked, this, [this, i]() {
            const int absIdx = currentPage_ * 8 + i;
            selectedAbsSlot_ = absIdx;
            userSelected_ = true;
            emit selectionChanged(absIdx);
            emit itemSelected(currentBank_, absIdx);
        });
    }

    centerRow->addLayout(leftBanks, 1);
    centerRow->addWidget(centerFrame, 3);
    centerRow->addLayout(rightBanks, 1);
    mainLayout->addLayout(centerRow, 1);

    // Bottom: Criar, Editar, Renomear, Excluir, Salvar, Voltar
    auto* actionsRow = new QHBoxLayout();
    actionsRow->setSpacing(6);
    for (const QString& act : {"Criar", "Editar", "Renomear", "Excluir", "Salvar"}) {
        auto* actBtn = new QPushButton(act, this);
        actBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        actBtn->setStyleSheet("QPushButton { background-color: #23262d; border: 1px solid #3e4552; border-radius: 4px; font-size: 11px; font-weight: bold; padding: 5px; color: #e6e8ec; } QPushButton:hover { background-color: #323741; }");
        if (act == "Criar") {
            connect(actBtn, &QPushButton::clicked, this, [this]() {
                emit createRequested(currentBank_, currentPage_ * 8);
            });
        } else if (act == "Editar") {
            connect(actBtn, &QPushButton::clicked, this, [this]() {
                emit editRequested(currentBank_, selectedAbsSlot_);
            });
        } else if (act == "Renomear") {
            connect(actBtn, &QPushButton::clicked, this, [this]() {
                emit renameRequested(currentBank_, selectedAbsSlot_);
            });
        } else if (act == "Excluir") {
            connect(actBtn, &QPushButton::clicked, this, [this]() {
                emit deleteRequested(currentBank_, selectedAbsSlot_);
            });
        } else if (act == "Salvar") {
            connect(actBtn, &QPushButton::clicked, this, &BrowserView::saveRequested);
        }
        if (act == "Criar" || act == "Editar" || act == "Salvar") {
            createEditSaveButtons_.append(actBtn);
        }
        actionsRow->addWidget(actBtn);
    }
    importSetButton_ = new QPushButton("Importar .SET", this);
    importSetButton_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    importSetButton_->setStyleSheet("QPushButton { background-color: #2e333d; border: 1px solid #ef6c00; border-radius: 4px; font-size: 11px; font-weight: bold; padding: 5px; color: #ffcc80; }");
    importSetButton_->setVisible(false);
    connect(importSetButton_, &QPushButton::clicked, this, &BrowserView::importSetRequested);
    actionsRow->addWidget(importSetButton_);

    sendToKorgBtn_ = new QPushButton(QStringLiteral("Enviar p/ KORG"), this);
    sendToKorgBtn_->setObjectName(QStringLiteral("btnSendToKorg"));
    sendToKorgBtn_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    sendToKorgBtn_->setStyleSheet("QPushButton { background-color: #23262d; border: 1px solid #3e4552; border-radius: 4px; font-size: 11px; font-weight: bold; padding: 5px; color: #e6e8ec; } QPushButton:hover { background-color: #323741; } QPushButton:disabled { color: #69737f; }");
    sendToKorgBtn_->setVisible(false);
    connect(sendToKorgBtn_, &QPushButton::clicked, this, &BrowserView::sendToKorgRequested);
    actionsRow->addWidget(sendToKorgBtn_);

    receiveFromKorgBtn_ = new QPushButton(QStringLiteral("Receber do KORG"), this);
    receiveFromKorgBtn_->setObjectName(QStringLiteral("btnRecvFromKorg"));
    receiveFromKorgBtn_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    receiveFromKorgBtn_->setStyleSheet("QPushButton { background-color: #23262d; border: 1px solid #3e4552; border-radius: 4px; font-size: 11px; font-weight: bold; padding: 5px; color: #e6e8ec; } QPushButton:hover { background-color: #323741; } QPushButton:disabled { color: #69737f; }");
    receiveFromKorgBtn_->setVisible(false);
    connect(receiveFromKorgBtn_, &QPushButton::clicked, this, &BrowserView::receiveFromKorgRequested);
    actionsRow->addWidget(receiveFromKorgBtn_);

    auto* backBtn = new QPushButton("Voltar", this);
    backBtn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    backBtn->setStyleSheet("QPushButton { background-color: #1976d2; border: 1px solid #42a5f5; border-radius: 4px; font-size: 11px; font-weight: bold; padding: 5px; color: #ffffff; }");
    connect(backBtn, &QPushButton::clicked, this, &BrowserView::backRequested);
    actionsRow->addWidget(backBtn);
    mainLayout->addLayout(actionsRow);

    updatePageDisplay();
}

void BrowserView::setItems(const QStringList& allItems) {
    const int prevSel = selectedAbsSlot_;
    allItems_ = allItems;
    if (allItems_.isEmpty()) {
        selectedAbsSlot_ = -1;
        userSelected_ = false;
        currentPage_ = 0;
    } else if (prevSel >= 0 && prevSel < allItems_.size()) {
        selectedAbsSlot_ = prevSel; // preserva a selecao (refresh na mesma posicao)
        currentPage_ = selectedAbsSlot_ / 8;
    } else {
        selectedAbsSlot_ = 0; // selecao visual interna; NAO e escolha do usuario
        userSelected_ = false;
        currentPage_ = 0;
    }
    updatePageDisplay();
    for (int i = 0; i < 8; ++i) {
        if (slotButtons_[i]) {
            slotButtons_[i]->setChecked(false);
        }
    }
    if (selectedAbsSlot_ >= 0) {
        const int slotInPage = selectedAbsSlot_ % 8;
        if (slotInPage >= 0 && slotInPage < 8 && slotButtons_[slotInPage]) {
            slotButtons_[slotInPage]->setChecked(true);
        }
    }
}

void BrowserView::selectAbsSlot(int absSlot) {
    if (absSlot < 0 || absSlot >= allItems_.size()) {
        return;
    }
    selectedAbsSlot_ = absSlot;
    userSelected_ = true;
    currentPage_ = absSlot / 8;
    updatePageDisplay();
    for (int i = 0; i < 8; ++i) {
        if (slotButtons_[i]) slotButtons_[i]->setChecked(false);
    }
    const int slotInPage = absSlot % 8;
    if (slotInPage >= 0 && slotInPage < 8 && slotButtons_[slotInPage]) {
        slotButtons_[slotInPage]->setChecked(true);
    }
    emit selectionChanged(absSlot);
}

void BrowserView::setTargetContextLabel(const QString& label) {
    if (targetContextLabel_) {
        targetContextLabel_->setText(label);
    }
}

void BrowserView::updatePageDisplay() {
    const int totalPages = std::max(1, (static_cast<int>(allItems_.size()) + 7) / 8);
    currentPage_ = std::clamp(currentPage_, 0, totalPages - 1);

    const int windowStart = (currentPage_ / 4) * 4;
    for (int p = 0; p < 4; ++p) {
        const int pageNum = windowStart + p;
        pageButtons_[p]->setText(QString::number(pageNum + 1));
        pageButtons_[p]->setEnabled(pageNum < totalPages);
        pageButtons_[p]->setChecked(pageNum == currentPage_);
    }
    if (pageInfoLabel_) {
        pageInfoLabel_->setText(QString("%1/%2").arg(currentPage_ + 1).arg(totalPages));
    }

    for (int i = 0; i < 8; ++i) {
        const int absIdx = currentPage_ * 8 + i;
        if (absIdx < allItems_.size()) {
            slotButtons_[i]->setText(QString("%1: %2").arg(absIdx + 1).arg(allItems_[absIdx]));
            slotButtons_[i]->setEnabled(true);
        } else {
            slotButtons_[i]->setText(QString("%1: Vazio").arg(absIdx + 1));
            slotButtons_[i]->setEnabled(false);
        }
    }
}

void BrowserView::setImportSetVisible(bool visible) {
    if (importSetButton_) {
        importSetButton_->setVisible(visible);
    }
}

void BrowserView::setKorgUsbVisible(bool visible) {
    if (sendToKorgBtn_) sendToKorgBtn_->setVisible(visible);
    if (receiveFromKorgBtn_) receiveFromKorgBtn_->setVisible(visible);
}

void BrowserView::setKorgUsbEnabled(bool enabled, const QString& tooltip) {
    if (sendToKorgBtn_) {
        sendToKorgBtn_->setEnabled(enabled);
        sendToKorgBtn_->setToolTip(tooltip);
    }
    if (receiveFromKorgBtn_) {
        receiveFromKorgBtn_->setEnabled(enabled);
        receiveFromKorgBtn_->setToolTip(tooltip);
    }
}

void BrowserView::setBankNames(const QStringList& bankNames) {
    for (int i = 0; i < 16 && i < bankNames.size(); ++i) {
        if (bankButtons_[static_cast<std::size_t>(i)]) {
            bankButtons_[static_cast<std::size_t>(i)]->setText(bankNames[i]);
        }
    }
}

void BrowserView::setCreateEditSaveVisible(bool visible) {
    for (QPushButton* btn : createEditSaveButtons_) {
        if (btn) btn->setVisible(visible);
    }
}

void BrowserView::setCategoryEnabled(int index, bool enabled) {
    if (index < 0 || index >= catButtons_.size()) return;
    QPushButton* btn = catButtons_.at(index);
    if (!btn) return;
    btn->setEnabled(enabled);
    btn->setCheckable(enabled);
    btn->setToolTip(enabled ? QString() : QStringLiteral("Vazio")); 
}

void BrowserView::setBankEnabled(int index, bool enabled) {
    if (index < 0 || index >= 16) return;
    QPushButton* btn = bankButtons_[static_cast<std::size_t>(index)];
    if (!btn) return;
    btn->setEnabled(enabled);
    btn->setCheckable(enabled);
    btn->setToolTip(enabled ? QString() : QStringLiteral("Vazio"));
}

} // namespace prosound::ui
