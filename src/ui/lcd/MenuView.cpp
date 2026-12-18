#include "ui/lcd/MenuView.hpp"
#include "ui/ThemeLoader.hpp"

#include <QApplication>
#include <QComboBox>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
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

    korgUsbBtn_ = new QPushButton(QStringLiteral("KORG USB — ENVIAR / RECEBER RITMO"), mainMenuPage);
    korgUsbBtn_->setObjectName(QStringLiteral("menuKorgUsbBtn"));
    korgUsbBtn_->setMinimumHeight(44);
    korgUsbBtn_->setStyleSheet("QPushButton { background-color: #141d26; border: 1px solid #2e3f52; border-radius: 6px; font-size: 13px; font-weight: bold; color: #4fc3f7; text-align: left; padding: 8px 14px; } QPushButton:hover { border-color: #4fc3f7; }");
    connect(korgUsbBtn_, &QPushButton::clicked, this, &MenuView::korgUsbRequested);
    mainMenuLayout->addWidget(korgUsbBtn_);

    configBtn_ = new QPushButton("Configuracoes", mainMenuPage);
    configBtn_->setObjectName("menuConfigBtn");
    configBtn_->setMinimumHeight(44);
    configBtn_->setStyleSheet("QPushButton { background-color: #141d26; border: 1px solid #2e3f52; border-radius: 6px; font-size: 13px; font-weight: bold; color: #4fc3f7; text-align: left; padding: 8px 14px; } QPushButton:hover { border-color: #4fc3f7; }");
    connect(configBtn_, &QPushButton::clicked, this, [this]() { stack_->setCurrentIndex(2); });
    mainMenuLayout->addWidget(configBtn_);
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

    // Page 2: Configuracoes (switch START sem Korg / Modo Simulacao)
    auto* cfgPage = new QWidget(stack_);
    auto* cfgLayout = new QVBoxLayout(cfgPage);
    cfgLayout->setContentsMargins(4, 4, 4, 4);
    cfgLayout->setSpacing(8);

    auto* cfgTitle = new QLabel("CONFIGURACOES", cfgPage);
    cfgTitle->setStyleSheet("font-size: 13px; font-weight: bold; color: #ffb74d;");
    cfgLayout->addWidget(cfgTitle);

    auto* simBox = new QFrame(cfgPage);
    simBox->setStyleSheet("QFrame { background-color: #14181f; border: 1px solid #262e3d; border-radius: 6px; }");
    auto* simLay = new QHBoxLayout(simBox);
    simLay->setContentsMargins(12, 12, 12, 12);
    simLay->setSpacing(12);
    auto* simTextWrap = new QVBoxLayout();
    auto* simTitle = new QLabel("START sem Korg (Modo Simulacao)", simBox);
    simTitle->setStyleSheet("font-size: 12px; font-weight: bold; color: #e6e8ec; border: none;");
    auto* simDesc = new QLabel(
        "Roda o motor e registra no LOG o que seria enviado ao teclado.\n"
        "Nao gera audio no PC. Nao envia SysEx.", simBox);
    simDesc->setStyleSheet("font-size: 10px; color: #90a4ae; border: none;");
    simTextWrap->addWidget(simTitle);
    simTextWrap->addWidget(simDesc);
    simLay->addLayout(simTextWrap, 1);

    simSwitchBtn_ = new QPushButton("OFF", simBox);
    simSwitchBtn_->setObjectName("menuSimSwitch");
    simSwitchBtn_->setCheckable(true);
    simSwitchBtn_->setFixedSize(70, 30);
    simSwitchBtn_->setCursor(Qt::PointingHandCursor);
    connect(simSwitchBtn_, &QPushButton::clicked, this, [this]() {
        if (simLocked_) {
            // LiveShow: switch TRAVADO (disabled). Nao ha modal nem troca de modo
            // por aqui; trocar de modo so pelo OperationModeDialog.
            return;
        }
        setSimulationEnabled(!simEnabled_);
        emit simulationToggled(simEnabled_);
    });
    simLay->addWidget(simSwitchBtn_, 0);
    cfgLayout->addWidget(simBox);

    auto* themeBox = new QFrame(cfgPage);
    themeBox->setStyleSheet("QFrame { background-color: #14181f; border: 1px solid #262e3d; border-radius: 6px; }");
    auto* themeLay = new QHBoxLayout(themeBox);
    themeLay->setContentsMargins(12, 12, 12, 12);
    themeLay->setSpacing(12);
    auto* themeTextWrap = new QVBoxLayout();
    auto* themeTitle = new QLabel("Tema Visual (Aparencia)", themeBox);
    themeTitle->setStyleSheet("font-size: 12px; font-weight: bold; color: #e6e8ec; border: none;");
    auto* themeDesc = new QLabel("Troca em tempo real sem reiniciar o aplicativo.", themeBox);
    themeDesc->setStyleSheet("font-size: 10px; color: #90a4ae; border: none;");
    themeTextWrap->addWidget(themeTitle);
    themeTextWrap->addWidget(themeDesc);
    themeLay->addLayout(themeTextWrap, 1);

    themeCombo_ = new QComboBox(themeBox);
    themeCombo_->setObjectName(QStringLiteral("menuThemeCombo"));
    themeCombo_->setMinimumWidth(190);
    {
        const QSignalBlocker blocker(themeCombo_);
        const QList<ThemeInfo> themes = ThemeLoader::availableThemes();
        for (const ThemeInfo& info : themes) {
            themeCombo_->addItem(info.name, info.id);
        }
        const int curIdx = themeCombo_->findData(ThemeLoader::currentThemeId());
        if (curIdx >= 0) {
            themeCombo_->setCurrentIndex(curIdx);
        }
    }
    connect(themeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (idx < 0 || !themeCombo_) return;
        const QString themeId = themeCombo_->itemData(idx).toString();
        if (ThemeLoader::applyTheme(themeId)) {
            ThemeLoader::saveThemePreference(themeId);
            for (QWidget* w : QApplication::topLevelWidgets()) {
                w->update();
            }
            emit themeChanged(themeId);
        }
    });
    themeLay->addWidget(themeCombo_, 0);
    cfgLayout->addWidget(themeBox);
    cfgLayout->addStretch(1);

    auto* cfgBackRow = new QHBoxLayout();
    cfgBackRow->addStretch(1);
    auto* cfgBackBtn = new QPushButton("Voltar ao Menu", cfgPage);
    cfgBackBtn->setStyleSheet("QPushButton { background-color: #23262d; border: 1px solid #3e4552; border-radius: 4px; font-size: 11px; padding: 5px 14px; color: #e6e8ec; }");
    connect(cfgBackBtn, &QPushButton::clicked, stack_, [this]() { stack_->setCurrentIndex(0); });
    cfgBackRow->addWidget(cfgBackBtn);
    cfgLayout->addLayout(cfgBackRow);

    stack_->addWidget(cfgPage);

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

void MenuView::setSimulationEnabled(bool enabled) {
    if (simLocked_) {
        enabled = false; // LiveShow: travado total, nunca ON
    }
    simEnabled_ = enabled;
    if (!simSwitchBtn_) {
        return;
    }
    simSwitchBtn_->setChecked(enabled);
    simSwitchBtn_->setText(enabled ? "ON" : "OFF");
    const QString onStyle =
        "QPushButton { background-color: #2e7d32; border: 1px solid #66bb6a; border-radius: 4px; "
        "color: #ffffff; font-size: 12px; font-weight: bold; }";
    const QString offStyle =
        "QPushButton { background-color: #1c2026; border: 1px solid #3e4552; border-radius: 4px; "
        "color: #90a4ae; font-size: 12px; font-weight: bold; }";
    const QString lockStyle =
        "QPushButton { background-color: #10141a; border: 1px solid #1e2731; border-radius: 4px; "
        "color: #4a525c; font-size: 12px; font-weight: bold; }";
    simSwitchBtn_->setEnabled(!simLocked_); // travado total em LiveShow: sem clique
    simSwitchBtn_->setCursor(simLocked_ ? Qt::ArrowCursor : Qt::PointingHandCursor);
    simSwitchBtn_->setStyleSheet(simLocked_ ? lockStyle : (enabled ? onStyle : offStyle));
    simSwitchBtn_->setToolTip(
        simLocked_
            ? QStringLiteral("Modo Simulacao so em Laboratory (LAB). Trocar de modo: LIVE (topo).")
            : QStringLiteral("Liga/desliga o Modo Simulacao (START sem Korg)."));
}

void MenuView::setSimulationLocked(bool locked) {
    simLocked_ = locked;
    if (locked) {
        simEnabled_ = false;
    }
    setSimulationEnabled(simEnabled_);
}

} // namespace prosound::ui
