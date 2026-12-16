#include "ui/lcd/MenuView.hpp"

#include <QApplication>
#include <QComboBox>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace prosound::ui {

MenuView::MenuView(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(6);

    stack_ = new QStackedWidget(this);

    // Page 0: Main Menu
    auto* mainMenuPage = new QWidget(stack_);
    auto* mainMenuLayout = new QVBoxLayout(mainMenuPage);
    mainMenuLayout->setContentsMargins(4, 4, 4, 4);
    mainMenuLayout->setSpacing(8);

    auto* menuTitle = new QLabel("MENU DO SISTEMA", mainMenuPage);
    menuTitle->setStyleSheet("font-size: 13px; font-weight: bold; color: #ffb74d;");
    mainMenuLayout->addWidget(menuTitle);

    auto* packBtn = new QPushButton("Pack Instalação (Importar / Exportar)", mainMenuPage);
    packBtn->setMinimumHeight(44);
    packBtn->setStyleSheet("QPushButton { background-color: #141d26; border: 1px solid #2e3f52; border-radius: 6px; font-size: 13px; font-weight: bold; color: #4fc3f7; text-align: left; padding: 8px 14px; } QPushButton:hover { border-color: #4fc3f7; }");
    mainMenuLayout->addWidget(packBtn);
    mainMenuLayout->addStretch(1);

    auto* backRow = new QHBoxLayout();
    backRow->addStretch(1);
    auto* backBtn = new QPushButton("Voltar", mainMenuPage);
    backBtn->setStyleSheet("QPushButton { background-color: #1976d2; border: 1px solid #42a5f5; border-radius: 4px; font-size: 11px; font-weight: bold; padding: 5px 14px; color: #ffffff; }");
    connect(backBtn, &QPushButton::clicked, this, &MenuView::backRequested);
    backRow->addWidget(backBtn);
    mainMenuLayout->addLayout(backRow);

    stack_->addWidget(mainMenuPage);

    // Page 1: Pack Instalacao
    auto* packPage = new QWidget(stack_);
    auto* packLayout = new QVBoxLayout(packPage);
    packLayout->setContentsMargins(4, 4, 4, 4);
    packLayout->setSpacing(8);

    auto* packTitle = new QLabel("Pack Instalação — SoundFont (.sf2) e Packs", packPage);
    packTitle->setStyleSheet("font-size: 13px; font-weight: bold; color: #4fc3f7;");
    packLayout->addWidget(packTitle);

    auto* importBox = new QFrame(packPage);
    importBox->setStyleSheet("QFrame { background-color: #14181f; border: 1px solid #262e3d; border-radius: 6px; }");
    auto* importLayout = new QVBoxLayout(importBox);
    importLayout->setContentsMargins(10, 10, 10, 10);
    importLayout->setSpacing(8);

    auto* btnRow = new QHBoxLayout();
    btnRow->setSpacing(8);
    importBtn_ = new QPushButton("+ Adicionar .sf2...", importBox);
    importBtn_->setStyleSheet("QPushButton { background-color: #2e7d32; border: 1px solid #66bb6a; border-radius: 4px; font-size: 12px; font-weight: bold; padding: 8px 14px; color: #ffffff; } QPushButton:disabled { background-color: #1f3322; color: #78909c; }");

    importKorgBtn_ = new QPushButton("+ Importar Korg (.ins/.csv)", importBox);
    importKorgBtn_->setObjectName("menuKorgImportBtn");

    auto* destLabel = new QLabel("Destino:", importBox);
    destLabel->setStyleSheet("font-size: 11px; color: #b0bec5; border: none;");
    targetUserCombo_ = new QComboBox(importBox);
    for (int u = 1; u <= 10; ++u) {
        targetUserCombo_->addItem(QString("U%1").arg(u), u - 1);
    }
    targetUserCombo_->setStyleSheet("QComboBox { background-color: #1c2026; border: 1px solid #3e4552; border-radius: 4px; padding: 5px 10px; color: #e6e8ec; font-size: 11px; }");

    exportBtn_ = new QPushButton("Exportar Pack... (Em breve)", importBox);
    exportBtn_->setEnabled(false);
    exportBtn_->setToolTip("Exportação de Pack completo estará disponível em uma etapa futura.");
    exportBtn_->setStyleSheet("QPushButton { background-color: #1c2026; border: 1px solid #2e333d; border-radius: 4px; font-size: 11px; padding: 8px 14px; color: #607d8b; }");

    btnRow->addWidget(importBtn_);
    btnRow->addWidget(importKorgBtn_);
    btnRow->addWidget(destLabel);
    btnRow->addWidget(targetUserCombo_);
    btnRow->addWidget(exportBtn_);
    btnRow->addStretch(1);
    importLayout->addLayout(btnRow);

    progressBar_ = new QProgressBar(importBox);
    progressBar_->setRange(0, 0); // Indeterminate busy indicator
    progressBar_->setTextVisible(false);
    progressBar_->setFixedHeight(8);
    progressBar_->setVisible(false);
    progressBar_->setStyleSheet("QProgressBar { background-color: #111318; border: 1px solid #262a33; border-radius: 4px; } QProgressBar::chunk { background-color: #ef6c00; border-radius: 3px; }");
    importLayout->addWidget(progressBar_);

    statusLabel_ = new QLabel("Estado: Vazio (nenhum .sf2 carregado)", importBox);
    statusLabel_->setStyleSheet("font-size: 11px; color: #90a4ae; border: none;");
    importLayout->addWidget(statusLabel_);

    packLayout->addWidget(importBox);

    libraryList_ = new QListWidget(packPage);
    libraryList_->setStyleSheet(
        "QListWidget { background-color: #11141b; border: 1px solid #262e3d; border-radius: 6px; color: #e6e8ec; font-size: 11px; padding: 4px; }"
        "QListWidget::item { padding: 6px 8px; border-bottom: 1px solid #1c222e; }"
        "QListWidget::item:selected { background-color: #1e3a5f; color: #ffffff; }");
    packLayout->addWidget(libraryList_, 1);

    auto* libActionsRow = new QHBoxLayout();
    libActionsRow->setSpacing(6);
    prioUpBtn_ = new QPushButton("Prioridade ↑", packPage);
    prioDownBtn_ = new QPushButton("Prioridade ↓", packPage);
    removeLibBtn_ = new QPushButton("Remover", packPage);
    const QString actionStyle = "QPushButton { background-color: #1c2026; border: 1px solid #3e4552; border-radius: 4px; font-size: 11px; padding: 5px 10px; color: #e6e8ec; }";
    prioUpBtn_->setStyleSheet(actionStyle);
    prioDownBtn_->setStyleSheet(actionStyle);
    removeLibBtn_->setStyleSheet("QPushButton { background-color: #4a1c1c; border: 1px solid #c62828; border-radius: 4px; font-size: 11px; padding: 5px 10px; color: #ffcdd2; }");
    libActionsRow->addWidget(prioUpBtn_);
    libActionsRow->addWidget(prioDownBtn_);
    libActionsRow->addWidget(removeLibBtn_);
    libActionsRow->addStretch(1);
    packLayout->addLayout(libActionsRow);

    auto* packBackRow = new QHBoxLayout();
    packBackRow->addStretch(1);
    auto* backToMenuBtn = new QPushButton("Voltar ao Menu", packPage);
    backToMenuBtn->setStyleSheet("QPushButton { background-color: #23262d; border: 1px solid #3e4552; border-radius: 4px; font-size: 11px; padding: 5px 14px; color: #e6e8ec; }");
    connect(backToMenuBtn, &QPushButton::clicked, stack_, [this]() { stack_->setCurrentIndex(0); });
    packBackRow->addWidget(backToMenuBtn);
    packLayout->addLayout(packBackRow);

    stack_->addWidget(packPage);
    root->addWidget(stack_, 1);

    connect(packBtn, &QPushButton::clicked, stack_, [this]() { stack_->setCurrentIndex(1); });
    connect(importBtn_, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(
            QApplication::activeWindow(), "Adicionar SoundFont (.sf2)", QString{}, "SoundFont (*.sf2)");
        if (!path.isEmpty()) {
            const int targetUser = targetUserCombo_ ? targetUserCombo_->currentData().toInt() : 0;
            emit importSf2Requested(path, targetUser);
        }
    });
    connect(importKorgBtn_, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(
            QApplication::activeWindow(), "Importar Catálogo Korg (.ins / .csv / .json)", QString{},
            "Catálogo Korg (*.ins *.csv *.json)");
        if (!path.isEmpty()) {
            const int targetUser = targetUserCombo_ ? targetUserCombo_->currentData().toInt() : 1;
            emit importKorgRequested(path, targetUser);
        }
    });
    connect(prioUpBtn_, &QPushButton::clicked, this, [this]() {
        const QString id = selectedLibraryId();
        if (!id.isEmpty()) emit moveLibraryPriorityRequested(id, +10);
    });
    connect(prioDownBtn_, &QPushButton::clicked, this, [this]() {
        const QString id = selectedLibraryId();
        if (!id.isEmpty()) emit moveLibraryPriorityRequested(id, -10);
    });
    connect(removeLibBtn_, &QPushButton::clicked, this, [this]() {
        const QString id = selectedLibraryId();
        if (!id.isEmpty()) emit removeLibraryRequested(id);
    });
}

QString MenuView::selectedLibraryId() const {
    if (!libraryList_) return {};
    auto* item = libraryList_->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString{};
}

void MenuView::setLibraries(const std::vector<PackLibraryRow>& rows) {
    if (!libraryList_) return;
    libraryList_->clear();
    for (const auto& r : rows) {
        const QString status = r.available ? "Ativo" : "Ausente";
        const QString text = QString("%1  |  %2 presets  |  U%3  |  Prio %4  |  [%5]")
                                 .arg(r.displayName)
                                 .arg(r.presetCount)
                                 .arg(r.targetUserIndex + 1)
                                 .arg(r.priority)
                                 .arg(status);
        auto* item = new QListWidgetItem(text, libraryList_);
        item->setData(Qt::UserRole, r.libraryId);
    }
    if (libraryList_->count() > 0) {
        libraryList_->setCurrentRow(0);
    }
}

void MenuView::setImportStatus(const QString& statusText, const QString& colorHex) {
    if (statusLabel_) {
        statusLabel_->setText(statusText);
        statusLabel_->setStyleSheet(QString("font-size: 11px; color: %1; border: none;").arg(colorHex));
    }
}

void MenuView::setLoadingState(bool loading, const QString& fileName) {
    if (importBtn_) {
        importBtn_->setEnabled(!loading);
    }
    if (progressBar_) {
        progressBar_->setVisible(loading);
    }
    if (loading) {
        setImportStatus(QString("Estado: Carregando %1...").arg(fileName), "#ffb74d");
    }
}

} // namespace prosound::ui
