#include "ui/dialogs/KorgUsbTransferDialog.hpp"

#include "core/KorgStyleBankBuilder.hpp"
#include "core/KorgStyleModel.hpp"
#include "core/SetStyleImporter.hpp"
#include "ui/ThemeLoader.hpp"

#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QLineEdit>
#include <QMessageBox>
#include <QRadioButton>
#include <QSet>
#include <QSignalBlocker>
#include <QProgressBar>
#include <QPushButton>
#include <QStackedWidget>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace prosound::ui {

using namespace prosound::core;

namespace {

enum PageIndex { kHome = 0, kSend = 1, kRecv = 2, kProgress = 3, kDone = 4 };

core::CopyConflict askConflict(QWidget* parent, const QString& text) {
    QMessageBox box(parent);
    box.setWindowTitle(QStringLiteral("Arquivo ja existe"));
    box.setText(text);
    box.setIcon(QMessageBox::Question);
    QPushButton* ov = box.addButton(QStringLiteral("Sobrescrever"), QMessageBox::AcceptRole);
    QPushButton* kb = box.addButton(QStringLiteral("Manter os dois"), QMessageBox::ActionRole);
    box.addButton(QStringLiteral("Cancelar"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() == ov) return core::CopyConflict::Overwrite;
    if (box.clickedButton() == kb) return core::CopyConflict::KeepBoth;
    return core::CopyConflict::Cancel;
}

QString sanitizeStyleFileName(const QString& styleName, const QString& fallbackSourcePath) {
    QString se = styleName.trimmed();
    se.replace(QLatin1Char('/'), QLatin1Char('_'));
    se.replace(QLatin1Char('\\'), QLatin1Char('_'));
    se.replace(QLatin1Char(':'), QLatin1Char('_'));
    if (se.isEmpty()) se = QFileInfo(fallbackSourcePath).completeBaseName();
    return se + QStringLiteral(".STY");
}

} // namespace

KorgUsbTransferDialog::KorgUsbTransferDialog(const std::function<bool()>& canTransferNow,
                                             const std::function<QString()>& blockReason,
                                             const QString& projectRoot,
                                             const QStringList& driveRootsOverride,
                                             const Prefill& prefill,
                                             QWidget* parent)
    : QDialog(parent),
      canTransferNow_(canTransferNow),
      blockReason_(blockReason),
      projectRoot_(projectRoot.isEmpty() ? QDir::currentPath() : projectRoot),
      driveRootsOverride_(driveRootsOverride),
      prefill_(prefill) {
    setObjectName(QStringLiteral("korgUsbDialog"));
    setWindowTitle(QStringLiteral("KORG USB"));
    setModal(true);
    resize(700, 540);
    QString checkIcon = QStringLiteral("assets/icons/usb_check.png");
    {
        const QString themePath = ui::ThemeLoader::resolveThemePath();
        const QString cand =
            QDir(QFileInfo(themePath).absolutePath()).filePath(QStringLiteral("../icons/usb_check.png"));
        if (QFile::exists(cand)) checkIcon = QDir::cleanPath(cand);
    }
    setStyleSheet(QStringLiteral(
        "QDialog#korgUsbDialog { background-color: #1c222b; color: #e6e8ec; }"
        "QLabel { color: #e6e8ec; font-size: 12px; }"
        "QPushButton { background-color: #23262d; color: #e6e8ec; border: 1px solid #3e4552; border-radius: 4px; padding: 6px 12px; font-size: 12px; font-weight: bold; }"
        "QPushButton:hover { background-color: #323741; }"
        "QPushButton:disabled { color: #69737f; background-color: #1a1e24; border-color: #2a2f38; }"
        "QPushButton#usbHomeSendBtn, QPushButton#usbHomeRecvBtn { background-color: #141d26; border: 1px solid #2e3f52; color: #4fc3f7; font-size: 15px; padding: 14px; text-align: left; border-radius: 6px; }"
        "QPushButton#usbHomeSendBtn:hover, QPushButton#usbHomeRecvBtn:hover { border-color: #4fc3f7; }"
        "QPushButton#usbSendStartBtn, QPushButton#usbRecvStartBtn { background-color: #1976d2; border: 1px solid #42a5f5; color: #ffffff; }"
        "QPushButton#usbSendStartBtn:disabled, QPushButton#usbRecvStartBtn:disabled { background-color: #1a1e24; border: 1px solid #2a2f38; color: #69737f; }"
        "QComboBox, QListWidget { background-color: #10151c; color: #e6e8ec; border: 1px solid #2e3f52; border-radius: 4px; padding: 4px; }"
        "QLineEdit { background-color: #10151c; color: #e6e8ec; border: 1px solid #2e3f52; border-radius: 4px; padding: 4px; }"
        "QLineEdit:focus { border-color: #4fc3f7; }"
        "QRadioButton { color: #e6e8ec; spacing: 6px; }"
        "QRadioButton:disabled { color: #69737f; }"
        "QRadioButton::indicator { width: 14px; height: 14px; border-radius: 7px; border: 1px solid #6b7a8c; background: #10151c; }"
        "QRadioButton::indicator:checked { background: #4fc3f7; border-color: #4fc3f7; }"
        "QListWidget::indicator { width: 14px; height: 14px; border: 1px solid #6b7a8c; border-radius: 2px; background: #10151c; }"
        "QListWidget::indicator:checked { background: #4fc3f7; border: 1px solid #4fc3f7; image: url(\"%1\"); }"
        "QLabel#usbSendErrorLabel, QLabel#usbRecvErrorLabel { color: #ff8a80; }"
        "QLabel#usbHomeStatusLabel, QLabel#usbProgressLabel { color: #ffd54f; }").arg(checkIcon));

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(16, 16, 16, 16);
    rootLayout->setSpacing(10);

    auto* title = new QLabel(QStringLiteral("KORG USB"), this);
    title->setStyleSheet(QStringLiteral("font-size: 15px; font-weight: bold; color: #ffb74d;"));
    rootLayout->addWidget(title);
    titleLabel_ = title;

    stack_ = new QStackedWidget(this);
    rootLayout->addWidget(stack_, 1);

    buildHomePage();
    buildSendPage();
    buildRecvPage();
    buildProgressPage();
    buildDonePage();

    lockTimer_ = new QTimer(this);
    lockTimer_->setInterval(500);
    connect(lockTimer_, &QTimer::timeout, this, &KorgUsbTransferDialog::refreshLockState);
    lockTimer_->start();

    refreshProjectBanks();
    refreshDrives();
    refreshLockState();
    showPage(kHome);

    // Pre-preenchimento (P-USB.3b) ou abertura direta pelo modo pedido
    if (prefill_.mode == Mode::Send) {
        if (sendUserCombo_ && prefill_.userIndex >= 0 && prefill_.userIndex < 10) {
            sendUserCombo_->setCurrentIndex(prefill_.userIndex);
        }
        refreshSendOrigin();
        if (sendSlotCombo_ && prefill_.slotIndex >= 0 && prefill_.slotIndex < 16) {
            sendSlotCombo_->setCurrentIndex(prefill_.slotIndex);
        }
        reloadSendItems();
        const bool hasSel = !prefill_.styleFilePath.isEmpty();
        if (sendModeSingle_) sendModeSingle_->setChecked(hasSel);
        if (sendModeMulti_) sendModeMulti_->setChecked(!hasSel);
        updateSendMode();
        refreshDrives();
        refreshSendSets();
        showPage(kSend);
    } else if (prefill_.mode == Mode::Receive) {
        if (prefill_.userIndex >= 0 && prefill_.userIndex < 10) {
            recvUserCombo_->setCurrentIndex(prefill_.userIndex);
        }
        refreshRecvSlots();
        if (prefill_.slotIndex >= 0 && prefill_.slotIndex < 16) {
            recvSlotCombo_->setCurrentIndex(prefill_.slotIndex);
        }
        showPage(kRecv);
        refreshDrives();
        refreshRecvBanks();
    } else if (prefill_.mode == Mode::Replace) {
        applyReplaceMode();
        showPage(kRecv);
        refreshDrives();
        refreshRecvBanks();
    }
}

KorgUsbTransferDialog::~KorgUsbTransferDialog() {
    if (worker_) {
        cancelRequested_.store(true);
        abortRequested_.store(true);
        worker_->wait(5000);
    }
}

void KorgUsbTransferDialog::reject() {
    if (busy_) {
        const auto res = QMessageBox::question(
            this, QStringLiteral("Cancelar"),
            QStringLiteral("Cancelar a transferencia em andamento?"));
        if (res != QMessageBox::Yes) return;
        cancelRequested_.store(true);
        abortRequested_.store(true);
        if (worker_) worker_->wait(5000);
        busy_ = false;
    }
    QDialog::reject();
}

void KorgUsbTransferDialog::buildHomePage() {
    auto* page = new QWidget(stack_);
    auto* lay = new QVBoxLayout(page);
    lay->setSpacing(12);

    homeSendBtn_ = new QPushButton(QStringLiteral("Enviar para o KORG"), page);
    homeSendBtn_->setObjectName(QStringLiteral("usbHomeSendBtn"));
    homeSendBtn_->setMinimumHeight(64);
    homeSendBtn_->setCursor(Qt::PointingHandCursor);

    homeRecvBtn_ = new QPushButton(QStringLiteral("Receber do KORG"), page);
    homeRecvBtn_->setObjectName(QStringLiteral("usbHomeRecvBtn"));
    homeRecvBtn_->setMinimumHeight(64);
    homeRecvBtn_->setCursor(Qt::PointingHandCursor);

    homeStatusLabel_ = new QLabel(QString(), page);
    homeStatusLabel_->setObjectName(QStringLiteral("usbHomeStatusLabel"));
    homeStatusLabel_->setWordWrap(true);

    homeCloseBtn_ = new QPushButton(QStringLiteral("Fechar"), page);
    homeCloseBtn_->setObjectName(QStringLiteral("usbHomeCloseBtn"));

    lay->addWidget(homeSendBtn_);
    lay->addWidget(homeRecvBtn_);
    lay->addSpacing(6);
    lay->addWidget(homeStatusLabel_);
    lay->addStretch(1);
    auto* bottom = new QHBoxLayout();
    bottom->addStretch(1);
    bottom->addWidget(homeCloseBtn_);
    lay->addLayout(bottom);

    connect(homeSendBtn_, &QPushButton::clicked, this, [this]() {
        if (canTransferNow_ && !canTransferNow_()) {
            refreshLockState();
            return;
        }
        showPage(kSend);
        refreshSendOrigin();
        reloadSendItems();
        updateSendMode();
        refreshDrives();
        refreshSendSets();
    });
    connect(homeRecvBtn_, &QPushButton::clicked, this, [this]() {
        if (canTransferNow_ && !canTransferNow_()) {
            refreshLockState();
            return;
        }
        showPage(kRecv);
        refreshDrives();
        refreshRecvSlots();
        refreshRecvBanks();
    });
    connect(homeCloseBtn_, &QPushButton::clicked, this, &QDialog::reject);

    stack_->addWidget(page);
}

void KorgUsbTransferDialog::buildSendPage() {
    auto* page = new QWidget(stack_);
    auto* lay = new QVBoxLayout(page);
    lay->setSpacing(8);

    auto* hdr = new QLabel(QStringLiteral("ENVIAR PARA O KORG"), page);
    hdr->setStyleSheet(QStringLiteral("font-size: 13px; font-weight: bold; color: #4fc3f7;"));
    lay->addWidget(hdr);

    sendInfoLabel_ = new QLabel(QString(), page);
    sendInfoLabel_->setObjectName(QStringLiteral("usbSendInfoLabel"));
    sendInfoLabel_->setWordWrap(true);
    lay->addWidget(sendInfoLabel_);

    auto addRow = [&](const QString& label, QWidget* w) {
        auto* row = new QHBoxLayout();
        auto* l = new QLabel(label, page);
        l->setMinimumWidth(130);
        row->addWidget(l);
        row->addWidget(w, 1);
        lay->addLayout(row);
    };

    // Modo de envio (P-USB.6)
    {
        auto* row = new QHBoxLayout();
        auto* l = new QLabel(QStringLiteral("Enviar:"), page);
        l->setMinimumWidth(130);
        row->addWidget(l);
        sendModeSingle_ = new QRadioButton(QStringLiteral("Só o selecionado"), page);
        sendModeSingle_->setObjectName(QStringLiteral("usbModeSingle"));
        sendModeMulti_ = new QRadioButton(QStringLiteral("Escolher vários"), page);
        sendModeMulti_->setObjectName(QStringLiteral("usbModeMulti"));
        sendModeAll_ = new QRadioButton(QStringLiteral("Todos do Slot"), page);
        sendModeAll_->setObjectName(QStringLiteral("usbModeAll"));
        sendModeSingle_->setChecked(true);
        row->addWidget(sendModeSingle_);
        row->addWidget(sendModeMulti_);
        row->addWidget(sendModeAll_);
        row->addStretch(1);
        lay->addLayout(row);
    }

    // Origem: Slot (ritmos) — no modo 1 mostra texto travado; nos modos 2/3 mostra os combos
    {
        auto* row = new QHBoxLayout();
        auto* l = new QLabel(QStringLiteral("Origem:"), page);
        l->setMinimumWidth(130);
        sendUserCombo_ = new QComboBox(page);
        sendUserCombo_->setObjectName(QStringLiteral("usbSendUserCombo"));
        sendSlotCombo_ = new QComboBox(page);
        sendSlotCombo_->setObjectName(QStringLiteral("usbSendSlotCombo"));
        sendOriginLabel_ = new QLabel(QString(), page);
        sendOriginLabel_->setObjectName(QStringLiteral("usbSendOriginLabel"));
        row->addWidget(l);
        row->addWidget(sendUserCombo_);
        row->addWidget(sendSlotCombo_, 1);
        row->addWidget(sendOriginLabel_, 1);
        lay->addLayout(row);
    }

    sendSingleHint_ = new QLabel(QString(), page);
    sendSingleHint_->setObjectName(QStringLiteral("usbSendSingleHint"));
    sendSingleHint_->setWordWrap(true);
    sendSingleHint_->setFixedHeight(140);
    sendSingleHint_->setStyleSheet(QStringLiteral("color: #9aa7b4; font-size: 11px; padding: 8px; border: 1px dashed #2e3f52; border-radius: 4px;"));
    sendSingleHint_->setVisible(false);
    lay->addWidget(sendSingleHint_);

    sendRhythmList_ = new QListWidget(page);
    sendRhythmList_->setObjectName(QStringLiteral("usbSendRhythmList"));
    sendRhythmList_->setFixedHeight(140);
    lay->addWidget(sendRhythmList_);

    sendCountLabel_ = new QLabel(QString(), page);
    sendCountLabel_->setObjectName(QStringLiteral("usbSendCountLabel"));
    sendCountLabel_->setWordWrap(true);
    lay->addWidget(sendCountLabel_);

    sendDestNameEdit_ = new QLineEdit(QStringLiteral("MEUSET.STY"), page);
    sendDestNameEdit_->setObjectName(QStringLiteral("usbSendDestName"));
    connect(sendDestNameEdit_, &QLineEdit::textChanged, this, [this](const QString&) {
        validateSendDestName();
        updateSendCounter();
    });
    connect(sendDestNameEdit_, &QLineEdit::textEdited, this, [this](const QString&) {
        sendDestEdited_ = true;
    });
    addRow(QStringLiteral("Banco novo (.STY):"), sendDestNameEdit_);

    sendDriveCombo_ = new QComboBox(page);
    sendDriveCombo_->setObjectName(QStringLiteral("usbSendDriveCombo"));
    sendDriveCombo_->setPlaceholderText(QStringLiteral("Nenhum KORG encontrado"));
    sendRefreshDrivesBtn_ = new QPushButton(QStringLiteral("Atualizar"), page);
    sendRefreshDrivesBtn_->setObjectName(QStringLiteral("usbSendRefreshBtn"));
    {
        auto* row = new QHBoxLayout();
        auto* l = new QLabel(QStringLiteral("Drive do KORG:"), page);
        l->setMinimumWidth(130);
        row->addWidget(l);
        row->addWidget(sendDriveCombo_, 1);
        row->addWidget(sendRefreshDrivesBtn_);
        lay->addLayout(row);
    }

    sendErrorLabel_ = new QLabel(QString(), page);
    sendErrorLabel_->setObjectName(QStringLiteral("usbSendErrorLabel"));
    sendErrorLabel_->setWordWrap(true);
    lay->addWidget(sendErrorLabel_);

    sendSetCombo_ = new QComboBox(page);
    sendSetCombo_->setObjectName(QStringLiteral("usbSendSetCombo"));
    sendSetCombo_->setPlaceholderText(QStringLiteral("Nenhum SET no drive"));
    sendNewSetBtn_ = new QPushButton(QStringLiteral("+ Novo SET…"), page);
    sendNewSetBtn_->setObjectName(QStringLiteral("usbSendNewSetBtn"));
    {
        auto* row = new QHBoxLayout();
        auto* l = new QLabel(QStringLiteral("SET no KORG:"), page);
        l->setMinimumWidth(130);
        row->addWidget(l);
        row->addWidget(sendSetCombo_, 1);
        row->addWidget(sendNewSetBtn_);
        lay->addLayout(row);
    }

    {
        auto* note = new QLabel(
            QStringLiteral("Leva só os ritmos; os sons precisam já estar no SET de destino."), page);
        note->setObjectName(QStringLiteral("usbSendSoundNote"));
        note->setWordWrap(true);
        note->setStyleSheet(QStringLiteral("color: #9aa7b4; font-size: 11px;"));
        lay->addWidget(note);
    }

    auto* btns = new QHBoxLayout();
    sendBackBtn_ = new QPushButton(QStringLiteral("Voltar"), page);
    sendBackBtn_->setObjectName(QStringLiteral("usbSendBackBtn"));
    sendStartBtn_ = new QPushButton(QStringLiteral("Enviar agora"), page);
    sendStartBtn_->setObjectName(QStringLiteral("usbSendStartBtn"));
    btns->addWidget(sendBackBtn_);
    btns->addStretch(1);
    btns->addWidget(sendStartBtn_);
    lay->addLayout(btns);

    connect(sendBackBtn_, &QPushButton::clicked, this, [this]() {
        sendErrorLabel_->clear();
        showPage(kHome);
    });
    connect(sendStartBtn_, &QPushButton::clicked, this, &KorgUsbTransferDialog::onSendClicked);
    connect(sendRefreshDrivesBtn_, &QPushButton::clicked, this, [this]() {
        refreshDrives();
        refreshSendSets();
    });
    connect(sendDriveCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { refreshSendSets(); });
    connect(sendNewSetBtn_, &QPushButton::clicked, this, [this]() {
        bool ok = false;
        const QString raw = QInputDialog::getText(
            this, QStringLiteral("Novo SET"),
            QStringLiteral("Nome do SET (ex.: MeuSet):"), QLineEdit::Normal,
            QStringLiteral("MeuSet"), &ok);
        if (!ok) return;
        const QString name = core::setFolderNameWithSuffix(raw);
        const QString setErr = core::setFolderNameError(name);
        if (!setErr.isEmpty()) {
            sendErrorLabel_->setText(QStringLiteral("Nome de SET inválido (%1).").arg(setErr));
            return;
        }
        int idx = sendSetCombo_->findText(name, Qt::MatchFixedString);
        if (idx < 0) {
            sendSetCombo_->addItem(name);
            idx = sendSetCombo_->findText(name, Qt::MatchFixedString);
        }
        sendSetCombo_->setCurrentIndex(idx);
        sendErrorLabel_->clear();
        refreshSendButtons();
    });

    auto modeChanged = [this]() {
        if (sendModeSingle_ || sendModeMulti_ || sendModeAll_) updateSendMode();
    };
    connect(sendModeSingle_, &QRadioButton::toggled, this, [modeChanged](bool) { modeChanged(); });
    connect(sendModeMulti_, &QRadioButton::toggled, this, [modeChanged](bool) { modeChanged(); });
    connect(sendModeAll_, &QRadioButton::toggled, this, [modeChanged](bool) { modeChanged(); });
    connect(sendUserCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        refreshSendOrigin();
        reloadSendItems();
        updateSendMode();
    });
    connect(sendSlotCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        reloadSendItems();
        updateSendMode();
    });
    connect(sendRhythmList_, &QListWidget::itemChanged, this, [this](QListWidgetItem*) { updateSendCounter(); });
    connect(sendSetCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { refreshSendButtons(); });

    stack_->addWidget(page);
}

void KorgUsbTransferDialog::buildRecvPage() {
    auto* page = new QWidget(stack_);
    auto* lay = new QVBoxLayout(page);
    lay->setSpacing(8);

    auto* hdr = new QLabel(QStringLiteral("RECEBER DO KORG"), page);
    hdr->setStyleSheet(QStringLiteral("font-size: 13px; font-weight: bold; color: #4fc3f7;"));
    lay->addWidget(hdr);

    recvInfoLabel_ = new QLabel(
        QStringLiteral("1. No teclado, salve antes: Media > Save > Save All / Style\n"
                       "2. Depois: Media > USB > Enable\n"
                       "3. Escolha os bancos do drive e o destino (User/Slot) e clique Receber."),
        page);
    recvInfoLabel_->setWordWrap(true);
    lay->addWidget(recvInfoLabel_);

    {
        auto* row = new QHBoxLayout();
        auto* l = new QLabel(QStringLiteral("Drive do KORG:"), page);
        l->setMinimumWidth(130);
        recvDriveCombo_ = new QComboBox(page);
        recvDriveCombo_->setObjectName(QStringLiteral("usbRecvDriveCombo"));
        recvRefreshDrivesBtn_ = new QPushButton(QStringLiteral("Atualizar"), page);
        recvRefreshDrivesBtn_->setObjectName(QStringLiteral("usbRecvRefreshBtn"));
        row->addWidget(l);
        row->addWidget(recvDriveCombo_, 1);
        row->addWidget(recvRefreshDrivesBtn_);
        lay->addLayout(row);
    }

    recvBanksList_ = new QListWidget(page);
    recvBanksList_->setObjectName(QStringLiteral("usbRecvBanksList"));
    recvBanksList_->setMinimumHeight(140);
    lay->addWidget(recvBanksList_, 1);

    {
        auto* row = new QHBoxLayout();
        auto* l1 = new QLabel(QStringLiteral("Destino: User"), page);
        recvUserCombo_ = new QComboBox(page);
        recvUserCombo_->setObjectName(QStringLiteral("usbRecvUserCombo"));
        for (int u = 1; u <= 10; ++u) recvUserCombo_->addItem(QStringLiteral("U%1").arg(u));
        auto* l2 = new QLabel(QStringLiteral("Slot"), page);
        recvSlotCombo_ = new QComboBox(page);
        recvSlotCombo_->setObjectName(QStringLiteral("usbRecvSlotCombo"));
        row->addWidget(l1);
        row->addWidget(recvUserCombo_);
        row->addWidget(l2);
        row->addWidget(recvSlotCombo_, 1);
        lay->addLayout(row);
    }

    recvErrorLabel_ = new QLabel(QString(), page);
    recvErrorLabel_->setObjectName(QStringLiteral("usbRecvErrorLabel"));
    recvErrorLabel_->setWordWrap(true);
    lay->addWidget(recvErrorLabel_);

    auto* btns = new QHBoxLayout();
    recvBackBtn_ = new QPushButton(QStringLiteral("Voltar"), page);
    recvBackBtn_->setObjectName(QStringLiteral("usbRecvBackBtn"));
    recvStartBtn_ = new QPushButton(QStringLiteral("Receber"), page);
    recvStartBtn_->setObjectName(QStringLiteral("usbRecvStartBtn"));
    btns->addWidget(recvBackBtn_);
    btns->addStretch(1);
    btns->addWidget(recvStartBtn_);
    lay->addLayout(btns);

    connect(recvBackBtn_, &QPushButton::clicked, this, [this]() {
        recvErrorLabel_->clear();
        showPage(kHome);
    });
    connect(recvStartBtn_, &QPushButton::clicked, this, &KorgUsbTransferDialog::onRecvClicked);
    connect(recvRefreshDrivesBtn_, &QPushButton::clicked, this, [this]() {
        refreshDrives();
        refreshRecvBanks();
    });
    connect(recvDriveCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { refreshRecvBanks(); });
    connect(recvUserCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { refreshRecvSlots(); });

    refreshRecvSlots();
    stack_->addWidget(page);
}

void KorgUsbTransferDialog::buildProgressPage() {
    auto* page = new QWidget(stack_);
    auto* lay = new QVBoxLayout(page);
    lay->setSpacing(12);

    progressLabel_ = new QLabel(QStringLiteral("Copiando..."), page);
    progressLabel_->setObjectName(QStringLiteral("usbProgressLabel"));
    progressLabel_->setWordWrap(true);
    lay->addWidget(progressLabel_);

    progressBar_ = new QProgressBar(page);
    progressBar_->setObjectName(QStringLiteral("usbProgressBar"));
    progressBar_->setRange(0, 100);
    progressBar_->setValue(0);
    lay->addWidget(progressBar_);
    lay->addStretch(1);

    progressCancelBtn_ = new QPushButton(QStringLiteral("Cancelar"), page);
    progressCancelBtn_->setObjectName(QStringLiteral("usbProgressCancelBtn"));
    auto* btns = new QHBoxLayout();
    btns->addStretch(1);
    btns->addWidget(progressCancelBtn_);
    lay->addLayout(btns);

    connect(progressCancelBtn_, &QPushButton::clicked, this, [this]() {
        cancelRequested_.store(true);
        progressLabel_->setText(QStringLiteral("Cancelando..."));
    });

    stack_->addWidget(page);
}

void KorgUsbTransferDialog::buildDonePage() {
    auto* page = new QWidget(stack_);
    auto* lay = new QVBoxLayout(page);
    lay->setSpacing(12);

    doneLabel_ = new QLabel(QString(), page);
    doneLabel_->setObjectName(QStringLiteral("usbDoneLabel"));
    doneLabel_->setWordWrap(true);
    doneLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    lay->addWidget(doneLabel_, 1);

    doneCloseBtn_ = new QPushButton(QStringLiteral("Concluir"), page);
    doneCloseBtn_->setObjectName(QStringLiteral("usbDoneCloseBtn"));
    auto* btns = new QHBoxLayout();
    btns->addStretch(1);
    btns->addWidget(doneCloseBtn_);
    lay->addLayout(btns);

    connect(doneCloseBtn_, &QPushButton::clicked, this, &QDialog::accept);
    stack_->addWidget(page);
}

void KorgUsbTransferDialog::showPage(int page) {
    if (!stack_) return;
    stack_->setCurrentIndex(page);
    refreshLockState();
    resizeToContent();
}

void KorgUsbTransferDialog::resizeToContent() {
    if (!stack_) return;
    QWidget* cur = stack_->currentWidget();
    if (!cur) return;
    QLayout* pl = cur->layout();
    if (!pl) return;
    pl->activate();
    const int titleH = titleLabel_ ? titleLabel_->sizeHint().height() : 20;
    const int h = 16 + titleH + 10 + pl->sizeHint().height() + 16;
    resize(width(), qBound(280, h, 760));
}

void KorgUsbTransferDialog::refreshLockState() {
    const bool can = canTransferNow_ ? canTransferNow_() : true;
    if (busy_) {
        const bool driveHere = !activeDriveRoot_.isEmpty() && QDir(activeDriveRoot_).exists();
        if (!abortRequested_.load() && core::transferMustAbort(can, driveHere)) {
            abortRequested_.store(true);
            abortReason_ = !driveHere
                               ? QStringLiteral("O drive do KORG saiu durante a transferência. Nada parcial foi mantido.")
                               : (blockReason_ ? blockReason_() : QStringLiteral("Transferência interrompida."));
        }
        return;
    }
    if (homeStatusLabel_) {
        if (can) {
            homeStatusLabel_->setText(QString());
        } else {
            const QString r = blockReason_ ? blockReason_()
                                           : QStringLiteral("Indisponivel no momento.");
            homeStatusLabel_->setText(r);
        }
    }
    if (homeSendBtn_) homeSendBtn_->setEnabled(can);
    if (homeRecvBtn_) homeRecvBtn_->setEnabled(can);
    refreshSendButtons();
    if (recvStartBtn_) recvStartBtn_->setEnabled(can);
}

void KorgUsbTransferDialog::refreshDrives() {
    drives_.clear();
    if (!driveRootsOverride_.isEmpty()) {
        for (const QString& root : driveRootsOverride_) {
            const core::UsbTransferDrive d = core::describeDrive(root);
            if (!d.rootPath.isEmpty()) drives_.append(d);
        }
    } else {
        drives_ = core::listUsbDrives();
        if (drives_.isEmpty()) drives_ = core::findKorgDriveCandidates();
    }
    for (QComboBox* combo : {sendDriveCombo_, recvDriveCombo_}) {
        if (!combo) continue;
        const QString prev = combo->currentData().toString();
        combo->blockSignals(true);
        combo->clear();
        int preferred = -1;
        for (int i = 0; i < drives_.size(); ++i) {
            const core::UsbTransferDrive& d = drives_.at(i);
            QString label = d.label;
            if (d.bytesTotal > 0 || d.bytesFree >= 0) {
                QString size;
                if (d.bytesTotal > 0) {
                    size = QStringLiteral("total: %1 MB, ").arg(d.bytesTotal / (1024 * 1024));
                }
                if (d.bytesFree >= 0) {
                    size += QStringLiteral("livre: %1 MB").arg(d.bytesFree / (1024 * 1024));
                }
                label += QStringLiteral("  (%1)").arg(size);
            }
            if (d.looksLikeKorg) label += QStringLiteral("  [KORG]");
            combo->addItem(label, d.rootPath);
            if (d.rootPath == prev) preferred = i;
            else if (preferred < 0 && d.looksLikeKorg) preferred = i;
        }
        if (preferred < 0 && !drives_.isEmpty()) preferred = 0;
        if (preferred >= 0) combo->setCurrentIndex(preferred);
        combo->blockSignals(false);
    }
    if (sendDriveCombo_) {
        sendDriveCombo_->setPlaceholderText(drives_.isEmpty() ? QStringLiteral("Nenhum KORG encontrado")
                                                              : QStringLiteral("Drive do KORG"));
    }
    if (recvDriveCombo_) recvDriveCombo_->setPlaceholderText(QStringLiteral("Nenhum KORG encontrado"));
    if (sendRefreshDrivesBtn_) {
        sendRefreshDrivesBtn_->setText(drives_.isEmpty() ? QStringLiteral("Procurar de novo")
                                                         : QStringLiteral("Atualizar"));
    }
    refreshSendSets();
}

void KorgUsbTransferDialog::refreshProjectBanks() {
    projectBanks_.clear();
    const auto countOf = [](const QString& path) {
        KorgStyleBank kb;
        if (!kb.loadFromFile(path)) return 0;
        return static_cast<int>(kb.styleSummaries().size());
    };

    // Prefill (P-USB.3b): o arquivo do slot selecionado e o banco inteiro a enviar.
    if (prefill_.mode == Mode::Send && !prefill_.styleFilePath.isEmpty() &&
        QFile::exists(prefill_.styleFilePath)) {
        BankSource bs;
        bs.path = prefill_.styleFilePath;
        bs.name = (prefill_.bankName.isEmpty() ? QFileInfo(prefill_.styleFilePath).completeBaseName()
                                               : prefill_.bankName) +
                  QStringLiteral(".STY");
        bs.styleCount = countOf(prefill_.styleFilePath);
        projectBanks_.append(bs);
    }

    QStringList setDirs;
    auto collectSets = [&setDirs](const QString& dirPath) {
        QDir d(dirPath);
        if (!d.exists()) return;
        for (const QString& e : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            if (e.endsWith(QStringLiteral(".SET"), Qt::CaseInsensitive)) setDirs.append(d.filePath(e));
        }
    };
    collectSets(projectRoot_);
    collectSets(projectRoot_ + QStringLiteral("/sf2"));

    QSet<QString> seen;
    for (const BankSource& b : projectBanks_) seen.insert(QDir::cleanPath(b.path));
    for (const QString& setDir : setDirs) {
        for (const core::SetBankInfo& b : SetStyleImporter::scanSetDirectory(setDir)) {
            if (b.styles.isEmpty()) continue;
            const QString fp = QDir::cleanPath(b.styles.first().sourceFilePath);
            if (seen.contains(fp)) continue;
            seen.insert(fp);
            BankSource bs;
            bs.path = fp;
            bs.name = QFileInfo(fp).fileName();
            bs.styleCount = b.styles.size();
            if (bs.name.compare(QStringLiteral("FAVORITE01.STY"), Qt::CaseInsensitive) == 0 &&
                bs.styleCount == 0) {
                bs.styleCount = countOf(fp);
            }
            projectBanks_.append(bs);
        }
    }

}


void KorgUsbTransferDialog::refreshSendSets() {
    if (!sendSetCombo_) return;
    const QString prev = sendSetCombo_->currentText();
    sendSetCombo_->blockSignals(true);
    sendSetCombo_->clear();
    const QString root = sendDriveCombo_ ? sendDriveCombo_->currentData().toString() : QString();
    if (!root.isEmpty()) {
        const QDir d(root);
        for (const QString& e : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            if (e.endsWith(QStringLiteral(".SET"), Qt::CaseInsensitive)) sendSetCombo_->addItem(e);
        }
    }
    const int idx = prev.isEmpty() ? -1 : sendSetCombo_->findText(prev, Qt::MatchFixedString);
    if (sendSetCombo_->count() > 0) {
        sendSetCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
    } else {
        sendSetCombo_->setCurrentIndex(-1);
    }
    sendSetCombo_->setPlaceholderText(sendSetCombo_->count() == 0
                                          ? QStringLiteral("Nenhum SET no drive — use + Novo SET…")
                                          : QStringLiteral("SET"));
    sendSetCombo_->blockSignals(false);
    if (sendErrorLabel_) {
        if (root.isEmpty()) {
            sendErrorLabel_->setText(
                QStringLiteral("KORG não encontrado como drive. Ligue o cabo e no KORG: Media > USB > Enable."));
        } else if (sendSetCombo_->count() == 0) {
            sendErrorLabel_->clear();
        } else if (sendErrorLabel_->text().contains(QStringLiteral("SET"))) {
            sendErrorLabel_->clear();
        }
    }
    refreshSendButtons();
    resizeToContent();
}

void KorgUsbTransferDialog::refreshRecvSlots() {
    if (!recvSlotCombo_) return;
    const int userIdx = std::clamp(recvUserCombo_ ? recvUserCombo_->currentIndex() : 0, 0, 9);
    const QStringList cats = SetStyleImporter::loadCategoryNames(userIdx);
    recvSlotCombo_->blockSignals(true);
    recvSlotCombo_->clear();
    for (int i = 0; i < 16; ++i) {
        recvSlotCombo_->addItem(QStringLiteral("Slot %1 — %2").arg(i + 1).arg(cats.value(i)));
    }
    recvSlotCombo_->blockSignals(false);
}

void KorgUsbTransferDialog::refreshRecvBanks() {
    if (!recvBanksList_) return;
    recvBanks_.clear();
    recvBankEntries_.clear();
    recvBanksList_->clear();
    const QString root = recvDriveCombo_ ? recvDriveCombo_->currentData().toString() : QString();
    if (root.isEmpty()) {
        if (recvErrorLabel_) {
            recvErrorLabel_->setText(
                QStringLiteral("KORG não encontrado como drive. Ligue o cabo e no KORG: Media > USB > Enable."));
        }
        return;
    }
    if (recvErrorLabel_) recvErrorLabel_->clear();
    recvBanks_ = core::scanDriveBanks(root);

    // cache de estilos por arquivo .STY (via scanSetDirectory de cada SET)
    QHash<QString, QList<core::SetStyleEntry>> entriesByFile;
    QSet<QString> scannedSets;
    for (const core::UsbDriveBank& b : recvBanks_) {
        const QFileInfo fi(b.styFilePath);
        QString styleDir = QDir::cleanPath(fi.absolutePath());
        QString setDir = styleDir;
        if (QFileInfo(styleDir).fileName().compare(QStringLiteral("STYLE"), Qt::CaseInsensitive) == 0) {
            setDir = QDir::cleanPath(QDir(styleDir).absoluteFilePath(QStringLiteral("..")));
        }
        if (!scannedSets.contains(setDir)) {
            scannedSets.insert(setDir);
            for (const core::SetBankInfo& sb : SetStyleImporter::scanSetDirectory(setDir)) {
                for (const core::SetStyleEntry& e : sb.styles) {
                    entriesByFile[QDir::cleanPath(QFileInfo(e.sourceFilePath).absoluteFilePath())].append(e);
                }
            }
        }
    }

    bool prefillChecked = false;
    for (int i = 0; i < recvBanks_.size(); ++i) {
        const core::UsbDriveBank& b = recvBanks_.at(i);
        recvBankEntries_.append(
            entriesByFile.value(QDir::cleanPath(QFileInfo(b.styFilePath).absoluteFilePath())));
        auto* item = new QListWidgetItem(recvBanksList_);
        QString label;
        if (!b.setFolderName.isEmpty()) {
            label = QStringLiteral("%1/STYLE/%2").arg(b.setFolderName, b.styFileName);
        } else {
            label = b.styFileName;
        }
        label += b.readable ? QStringLiteral("  (%1 ritmos)").arg(b.styleCount)
                            : QStringLiteral("  (ilegivel)");
        item->setText(label);
        if (b.readable) {
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(Qt::Unchecked);
            if (prefill_.mode == Mode::Receive && !prefillChecked && !prefill_.bankName.isEmpty() &&
                b.bankName.compare(prefill_.bankName, Qt::CaseInsensitive) == 0) {
                item->setCheckState(Qt::Checked);
                prefillChecked = true;
            }
        } else {
            item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
        }
    }
    if (replaceMode_) populateReplaceList();
}


void KorgUsbTransferDialog::refreshSendOrigin() {
    if (sendUserCombo_) {
        QSignalBlocker b(sendUserCombo_);
        sendUserCombo_->clear();
        for (int i = 0; i < 10; ++i) sendUserCombo_->addItem(QStringLiteral("User %1").arg(i + 1));
    }
    if (sendSlotCombo_) {
        QSignalBlocker b(sendSlotCombo_);
        const int user = sendUserCombo_ ? qBound(0, sendUserCombo_->currentIndex(), 9) : 0;
        const QStringList names = core::SetStyleImporter::loadCategoryNames(user, projectRoot_);
        const int prev = sendSlotCombo_->currentIndex();
        sendSlotCombo_->clear();
        for (int s = 0; s < 16; ++s) {
            sendSlotCombo_->addItem(QStringLiteral("Slot %1 — %2").arg(s + 1).arg(names.value(s)));
        }
        if (prev >= 0 && prev < 16) sendSlotCombo_->setCurrentIndex(prev);
    }
}

void KorgUsbTransferDialog::reloadSendItems() {
    sendItems_.clear();
    if (sendRhythmList_) sendRhythmList_->clear();
    const int user = sendUserCombo_ ? qBound(0, sendUserCombo_->currentIndex(), 9) : 0;
    const int slot = sendSlotCombo_ ? qBound(0, sendSlotCombo_->currentIndex(), 15) : 0;
    const QDir dir(QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                       .arg(projectRoot_)
                       .arg(user + 1)
                       .arg(slot + 1));
    const QStringList files = dir.entryList({QStringLiteral("*.STY"), QStringLiteral("*.sty")},
                                            QDir::Files | QDir::Readable, QDir::Name);
    for (const QString& f : files) {
        const QString path = dir.filePath(f);
        SendItem it;
        it.filePath = path;
        it.name = QFileInfo(f).completeBaseName();
        QFile mf(path + QStringLiteral(".meta.json"));
        if (mf.open(QIODevice::ReadOnly)) {
            const QJsonObject mo = QJsonDocument::fromJson(mf.readAll()).object();
            const QString sn = mo.value(QStringLiteral("styleName")).toString();
            if (!sn.isEmpty()) it.name = sn;
            it.internalIndex = mo.value(QStringLiteral("internalIndex")).toInt(0);
        }
        sendItems_.append(it);
        if (sendRhythmList_) {
            auto* item = new QListWidgetItem(it.name, sendRhythmList_);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(Qt::Unchecked);
        }
    }
    updateSendDestDefault();
}

void KorgUsbTransferDialog::updateSendMode() {
    const bool multi = sendModeMulti_ && sendModeMulti_->isChecked();
    const bool all = sendModeAll_ && sendModeAll_->isChecked();
    const bool single = !multi && !all;
    if (sendUserCombo_) {
        sendUserCombo_->setVisible(!single);
        sendUserCombo_->setEnabled(!single);
    }
    if (sendSlotCombo_) {
        sendSlotCombo_->setVisible(!single);
        sendSlotCombo_->setEnabled(!single);
    }
    if (sendOriginLabel_) {
        sendOriginLabel_->setVisible(single);
        if (single) {
            const QString u = sendUserCombo_ ? sendUserCombo_->currentText() : QString();
            const QString s = sendSlotCombo_ ? sendSlotCombo_->currentText() : QString();
            sendOriginLabel_->setText(QStringLiteral("%1 · %2").arg(u, s));
        }
    }
    if (sendRhythmList_) sendRhythmList_->setVisible(!single);
    if (sendSingleHint_) sendSingleHint_->setVisible(single);
    if (sendRhythmList_) {
        QSignalBlocker b(sendRhythmList_);
        if (all) {
            for (int i = 0; i < sendRhythmList_->count(); ++i) {
                sendRhythmList_->item(i)->setCheckState(Qt::Checked);
            }
        } else if (multi) {
            for (int i = 0; i < sendItems_.size() && i < sendRhythmList_->count(); ++i) {
                const bool sel = !prefill_.styleFilePath.isEmpty() &&
                                 QDir::cleanPath(sendItems_.at(i).filePath) ==
                                     QDir::cleanPath(prefill_.styleFilePath);
                sendRhythmList_->item(i)->setCheckState(sel ? Qt::Checked : Qt::Unchecked);
            }
        }
    }
    updateSendCounter();
    resizeToContent();
}

void KorgUsbTransferDialog::updateSendCounter() {
    if (!sendCountLabel_) return;
    const bool single = !(sendModeMulti_ && sendModeMulti_->isChecked()) &&
                        !(sendModeAll_ && sendModeAll_->isChecked());
    QStringList names;
    if (single) {
        if (!prefill_.styleName.isEmpty()) names << prefill_.styleName;
    } else if (sendRhythmList_) {
        for (int i = 0; i < sendItems_.size() && i < sendRhythmList_->count(); ++i) {
            if (sendRhythmList_->item(i)->checkState() == Qt::Checked) names << sendItems_.at(i).name;
        }
    }
    if (single) {
        QString dest = sendDestNameEdit_ ? sendDestNameEdit_->text().trimmed() : QString();
        if (dest.isEmpty()) dest = QStringLiteral("MEUSET.STY");
        const QString nm = names.isEmpty() ? QStringLiteral("(nenhum)") : names.first();
        if (sendInfoLabel_) {
            sendInfoLabel_->setVisible(true);
            sendInfoLabel_->setText(QStringLiteral("Enviar: %1 → %2").arg(nm, dest));
        }
        if (sendSingleHint_) {
            sendSingleHint_->setText(
                QStringLiteral("Modo 'Só o selecionado': envia apenas \"%1\". "
                               "Use 'Escolher vários' ou 'Todos do Slot' para mandar mais.")
                    .arg(nm));
        }
        sendCountLabel_->setVisible(false);
        return;
    }
    if (sendInfoLabel_) {
        sendInfoLabel_->setVisible(false);
        sendInfoLabel_->clear();
    }
    sendCountLabel_->setVisible(true);
    if (names.isEmpty()) {
        sendCountLabel_->setText(QStringLiteral("Serão enviados: 0 ritmos"));
        return;
    }
    QStringList shown = names;
    if (shown.size() > 6) {
        shown = shown.mid(0, 6);
        shown << QStringLiteral("...");
    }
    sendCountLabel_->setText(QStringLiteral("Serão enviados: %1 %2 (%3)")
                                 .arg(names.size())
                                 .arg(names.size() == 1 ? QStringLiteral("ritmo") : QStringLiteral("ritmos"))
                                 .arg(shown.join(QStringLiteral(", "))));
}

QList<core::StyleSource> KorgUsbTransferDialog::selectedSendSources() const {
    QList<core::StyleSource> out;
    const bool single = !(sendModeMulti_ && sendModeMulti_->isChecked()) &&
                        !(sendModeAll_ && sendModeAll_->isChecked());
    if (single) {
        if (!prefill_.styleFilePath.isEmpty()) {
            out.append({prefill_.styleFilePath, prefill_.internalIndex});
        }
        return out;
    }
    if (!sendRhythmList_) return out;
    for (int i = 0; i < sendItems_.size() && i < sendRhythmList_->count(); ++i) {
        if (sendRhythmList_->item(i)->checkState() == Qt::Checked) {
            out.append({sendItems_.at(i).filePath, sendItems_.at(i).internalIndex});
        }
    }
    return out;
}

bool KorgUsbTransferDialog::validateSendSelection(QString* err) const {
    const QList<core::StyleSource> src = selectedSendSources();
    if (src.isEmpty()) {
        if (err) *err = QStringLiteral("Nenhum ritmo marcado. Marque ao menos um.");
        return false;
    }
    if (src.size() > core::KorgStyleBankBuilder::kMaxStylesPerBank) {
        if (err) {
            *err = QStringLiteral("Limite do banco do Pa700: %1 ritmos (máx. %2).")
                       .arg(src.size())
                       .arg(core::KorgStyleBankBuilder::kMaxStylesPerBank);
        }
        return false;
    }
    return true;
}

void KorgUsbTransferDialog::updateSendDestDefault() {
    if (sendDestEdited_ || !sendDestNameEdit_) return;
    QString base;
    if (sendSlotCombo_) {
        const QString txt = sendSlotCombo_->currentText();
        const QString sep = QStringLiteral(" — ");
        const int p = txt.indexOf(sep);
        if (p >= 0) {
            const QString nm = txt.mid(p + sep.size()).trimmed();
            if (!nm.isEmpty() && !nm.startsWith(QStringLiteral("Slot "), Qt::CaseInsensitive)) base = nm;
        }
    }
    if (base.isEmpty()) base = QStringLiteral("MEUSET");
    QString clean;
    for (const QChar c : base) {
        clean += (c.isLetterOrNumber() || c == QLatin1Char(' ') || c == QLatin1Char('-') ||
                  c == QLatin1Char('_'))
                     ? c
                     : QChar(QLatin1Char('_'));
    }
    clean = clean.trimmed();
    if (clean.isEmpty()) clean = QStringLiteral("MEUSET");
    QString name = clean;
    if (!name.endsWith(QStringLiteral(".STY"), Qt::CaseInsensitive)) name += QStringLiteral(".STY");
    if (!core::isValidBankFileName(name)) name = QStringLiteral("MEUSET.STY");
    sendDestNameEdit_->setText(name);
    validateSendDestName();
}

void KorgUsbTransferDialog::validateSendDestName() {
    if (!sendDestNameEdit_) return;
    QString norm = sendDestNameEdit_->text().trimmed();
    if (norm.isEmpty()) norm = QStringLiteral("MEUSET.STY");
    if (!norm.endsWith(QStringLiteral(".STY"), Qt::CaseInsensitive)) norm += QStringLiteral(".STY");
    if (core::isValidBankFileName(norm)) {
        sendDestNameEdit_->setStyleSheet(QString());
        sendDestNameEdit_->setToolTip(QString());
    } else {
        sendDestNameEdit_->setStyleSheet(QStringLiteral("border: 1px solid #ff8a80;"));
        sendDestNameEdit_->setToolTip(
            QStringLiteral("Nome de banco inválido (sem \\ / : * ? \" < > |, termine com .STY)."));
    }
}

void KorgUsbTransferDialog::refreshSendButtons() {
    if (!sendStartBtn_) return;
    const bool can = canTransferNow_ ? canTransferNow_() : true;
    const bool hasDrive = sendDriveCombo_ && !sendDriveCombo_->currentData().toString().isEmpty();
    const bool hasSet = sendSetCombo_ && !sendSetCombo_->currentText().trimmed().isEmpty();
    const bool ok = can && hasDrive && hasSet && !busy_;
    sendStartBtn_->setEnabled(ok);
    QString tip;
    if (!ok) {
        if (!can) tip = blockReason_ ? blockReason_() : QStringLiteral("Indisponível no momento.");
        else if (!hasDrive) tip = QStringLiteral("Conecte o KORG: Media > USB > Enable.");
        else if (!hasSet) tip = QStringLiteral("Escolha ou crie um SET de destino.");
        else if (busy_) tip = QStringLiteral("Transferência em andamento.");
    }
    sendStartBtn_->setToolTip(tip);
    if (sendNewSetBtn_) {
        sendNewSetBtn_->setEnabled(hasDrive && !busy_);
        sendNewSetBtn_->setToolTip(hasDrive ? QString() : QStringLiteral("Conecte o KORG para criar um SET."));
    }
}

void KorgUsbTransferDialog::onSendClicked() {
    if (busy_) return;
    if (canTransferNow_ && !canTransferNow_()) {
        refreshLockState();
        return;
    }
    sendErrorLabel_->clear();

    QString selErr;
    if (!validateSendSelection(&selErr)) {
        sendErrorLabel_->setText(selErr);
        return;
    }
    const QList<core::StyleSource> sources = selectedSendSources();

    QString destName = sendDestNameEdit_ ? sendDestNameEdit_->text().trimmed() : QString();
    if (destName.isEmpty()) destName = QStringLiteral("MEUSET.STY");
    if (!destName.endsWith(QStringLiteral(".STY"), Qt::CaseInsensitive)) destName += QStringLiteral(".STY");
    if (!core::isValidBankFileName(destName)) {
        sendErrorLabel_->setText(
            QStringLiteral("Nome do banco inválido (letras/números, sem \\ / : * ? \" < > |, termine com .STY)."));
        return;
    }

    const QString driveRoot = sendDriveCombo_->currentData().toString();
    if (driveRoot.isEmpty() || !QDir(driveRoot).exists()) {
        sendErrorLabel_->setText(
            QStringLiteral("KORG não encontrado como drive. Ligue o cabo e no KORG: Media > USB > Enable."));
        return;
    }
    const QString rawSet = sendSetCombo_->currentText().trimmed();
    if (rawSet.isEmpty()) {
        sendErrorLabel_->setText(QStringLiteral("Escolha ou crie um SET de destino."));
        return;
    }
    const QString setNorm = core::setFolderNameWithSuffix(rawSet);
    const QString setErr = core::setFolderNameError(setNorm);
    if (!setErr.isEmpty()) {
        sendErrorLabel_->setText(QStringLiteral("Nome de SET inválido (%1).").arg(setErr));
        return;
    }

    // Nomes dos ritmos que vao (para repetidos e para a confirmacao).
    QStringList selNames;
    {
        const bool single = sendModeSingle_ && sendModeSingle_->isChecked();
        if (single) {
            if (!prefill_.styleName.isEmpty()) selNames << prefill_.styleName;
        } else if (sendRhythmList_) {
            for (int i = 0; i < sendItems_.size() && i < sendRhythmList_->count(); ++i) {
                if (sendRhythmList_->item(i)->checkState() == Qt::Checked) selNames << sendItems_.at(i).name;
            }
        }
    }
    {
        QSet<QString> seen;
        QStringList dups;
        for (const QString& n : selNames) {
            if (seen.contains(n) && !dups.contains(n)) dups << n;
            seen.insert(n);
        }
        if (!dups.isEmpty()) {
            const auto a = QMessageBox::question(
                this, QStringLiteral("Nomes repetidos"),
                QStringLiteral("Há ritmos com o mesmo nome (%1).\nEnviar assim mesmo?")
                    .arg(dups.join(QStringLiteral(", "))),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (a != QMessageBox::Yes) {
                sendErrorLabel_->setText(QStringLiteral("Envio cancelado."));
                return;
            }
        }
    }

    // Monta o banco novo (temp) - sem fallback para o banco inteiro.
    const QString tempDir = QDir::tempPath() + QStringLiteral("/sonus_usb_send");
    QDir().mkpath(tempDir);
    const QString tempSty = tempDir + QStringLiteral("/") + destName;
    const core::TransferResult built = core::KorgStyleBankBuilder::build(sources, tempSty);
    if (!built.ok) {
        sendErrorLabel_->setText(built.error.isEmpty()
                                     ? QStringLiteral("Não foi possível montar o banco. Nada foi enviado.")
                                     : built.error);
        return;
    }

    core::CopyConflict conflict = core::CopyConflict::Overwrite;
    const QString destPath = core::driveDestinationPath(driveRoot, setNorm, destName);
    if (!destPath.isEmpty() && QFile::exists(destPath)) {
        conflict = askConflict(this, QStringLiteral("ATENÇÃO — já existe %1 em %2.\nEscolha como proceder:")
                                         .arg(QFileInfo(destPath).fileName(), setNorm));
        if (conflict == core::CopyConflict::Cancel) {
            QFile::remove(tempSty);
            sendErrorLabel_->setText(QStringLiteral("Transferência cancelada."));
            return;
        }
    }

    QStringList listShown = selNames;
    if (listShown.size() > 8) {
        listShown = listShown.mid(0, 8);
        listShown << QStringLiteral("...");
    }
    const auto confirm = QMessageBox::question(
        this, QStringLiteral("Confirmar envio"),
        QStringLiteral("Enviar para o KORG\n\n"
                       "Drive: %1\n"
                       "Pasta destino: %2\n"
                       "Banco novo: %3\n"
                       "Ritmos (%4): %5\n\n"
                       "Este envio leva só os ritmos. Os sons precisam já estar no SET de destino.\n\n"
                       "Enviar agora?")
            .arg(sendDriveCombo_->currentText(), setNorm, destName)
            .arg(selNames.size())
            .arg(listShown.join(QStringLiteral(", "))),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (confirm != QMessageBox::Yes) {
        QFile::remove(tempSty);
        sendErrorLabel_->setText(QStringLiteral("Envio cancelado."));
        return;
    }

    busy_ = true;
    cancelRequested_.store(false);
    abortRequested_.store(false);
    lastPageBeforeProgress_ = kSend;
    activeDriveRoot_ = driveRoot;
    abortReason_.clear();
    showPage(kProgress);
    progressLabel_->setText(QStringLiteral("Montando e copiando para o KORG..."));
    progressBar_->setRange(0, 100);
    progressBar_->setValue(0);
    progressCancelBtn_->setEnabled(true);

    worker_ = QThread::create([this, tempSty, driveRoot, setNorm, destName, conflict]() {
        const core::TransferResult r = core::sendBankToDrive(
            tempSty, driveRoot, setNorm, destName, conflict,
            [this](qint64 done, qint64 total) {
                const int pct = total > 0 ? static_cast<int>((done * 100) / total) : 0;
                QMetaObject::invokeMethod(this, [this, pct]() { progressBar_->setValue(pct); },
                                          Qt::QueuedConnection);
            },
            [this]() { return cancelRequested_.load(); },
            [this, drv = driveRoot]() { return abortRequested_.load() || !QDir(drv).exists(); });
        QFile::remove(tempSty);
        QMetaObject::invokeMethod(this, [this, r, setNorm]() { onWorkerDoneSend(r, setNorm); },
                                  Qt::QueuedConnection);
    });
    connect(worker_, &QThread::finished, worker_, &QObject::deleteLater);
    worker_->start();
}

void KorgUsbTransferDialog::onWorkerDoneSend(const core::TransferResult& r, const QString& setFolder) {
    finishWorker();
    recordInterruptReason(!r.ok && (r.canceled || abortRequested_.load()));
    if (r.ok) {
        doneLabel_->setText(
            QStringLiteral("OK — %1 copiado para o KORG\n\n"
                           "Agora no teclado:\n"
                           "1. Media > USB > Disable\n"
                           "2. Media > Load > %2 > STYLE > %1")
                .arg(r.finalFileName, setFolder));
        showPage(kDone);
    } else if (r.canceled || abortRequested_.load()) {
        showPage(lastPageBeforeProgress_);
        sendErrorLabel_->setText(!abortReason_.isEmpty()
                                     ? abortReason_
                                     : QStringLiteral("Transferência cancelada."));
    } else {
        showPage(lastPageBeforeProgress_);
        sendErrorLabel_->setText(r.error.isEmpty() ? QStringLiteral("Falha ao copiar o arquivo.") : r.error);
    }
}

void KorgUsbTransferDialog::onRecvClicked() {
    if (replaceMode_) {
        onReplaceClicked();
        return;
    }
    if (busy_) return;
    if (canTransferNow_ && !canTransferNow_()) {
        refreshLockState();
        return;
    }
    recvErrorLabel_->clear();
    const QString driveRoot = recvDriveCombo_->currentData().toString();
    if (driveRoot.isEmpty() || !QDir(driveRoot).exists()) {
        recvErrorLabel_->setText(
            QStringLiteral("KORG não encontrado como drive. Ligue o cabo e no KORG: Media > USB > Enable."));
        return;
    }
    QList<int> checked;
    for (int i = 0; i < recvBanksList_->count() && i < recvBanks_.size(); ++i) {
        const QListWidgetItem* it = recvBanksList_->item(i);
        if (it && (it->flags() & Qt::ItemIsUserCheckable) && it->checkState() == Qt::Checked) {
            checked.append(i);
        }
    }
    if (checked.isEmpty()) {
        recvErrorLabel_->setText(QStringLiteral("Marque ao menos um banco para receber."));
        return;
    }
    const int userIdx = std::clamp(recvUserCombo_->currentIndex(), 0, 9);
    const int slotIdx = std::clamp(recvSlotCombo_->currentIndex(), 0, 15);
    const QString slotName = SetStyleImporter::loadCategoryNames(userIdx).value(slotIdx);

    // Pre-scan de conflitos (UI thread) -> pergunta unica
    const QString slotDir = QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                                .arg(projectRoot_)
                                .arg(userIdx + 1)
                                .arg(slotIdx + 1);
    int existingCount = 0;
    for (int idx : checked) {
        for (const core::SetStyleEntry& e : recvBankEntries_.value(idx)) {
            const QString fn = sanitizeStyleFileName(e.styleName, e.sourceFilePath);
            if (QFile::exists(QDir(slotDir).filePath(fn))) ++existingCount;
        }
    }
    core::CopyConflict policy = core::CopyConflict::Overwrite;
    if (existingCount > 0) {
        policy = askConflict(
            this, QStringLiteral("Ja existe(m) %1 arquivo(s) no Slot %2 — %3.\nEscolha como proceder:")
                      .arg(existingCount)
                      .arg(slotIdx + 1)
                      .arg(slotName));
        if (policy == core::CopyConflict::Cancel) {
            recvErrorLabel_->setText(QStringLiteral("Transferência cancelada."));
            return;
        }
    }

    busy_ = true;
    cancelRequested_.store(false);
    abortRequested_.store(false);
    lastPageBeforeProgress_ = kRecv;
    activeDriveRoot_ = driveRoot;
    abortReason_.clear();
    showPage(kProgress);
    progressLabel_->setText(QStringLiteral("Recebendo do KORG..."));
    progressBar_->setRange(0, 100);
    progressBar_->setValue(0);
    progressCancelBtn_->setEnabled(true);

    QList<core::UsbDriveBank> selectedBanks;
    QList<QList<core::SetStyleEntry>> selectedEntries;
    for (int idx : checked) {
        selectedBanks.append(recvBanks_.at(idx));
        selectedEntries.append(recvBankEntries_.value(idx));
    }

    worker_ = QThread::create([this, selectedBanks, selectedEntries, userIdx, slotIdx, slotName, policy, drv = driveRoot]() {
        int totalImported = 0;
        QStringList names;
        QStringList failed;
        core::ReceiveOptions opt;
        opt.userIndex = userIdx;
        opt.slotIndex = slotIdx;
        opt.projectRoot = projectRoot_;
        opt.backupBeforeOverwrite = true;
        opt.conflict = core::CopyConflict::Ask;
        opt.onConflict = [policy](int, const QString&) -> core::SlotConflictAction {
            switch (policy) {
            case core::CopyConflict::Overwrite: return core::SlotConflictAction::Overwrite;
            case core::CopyConflict::KeepBoth: return core::SlotConflictAction::KeepBoth;
            case core::CopyConflict::Cancel: return core::SlotConflictAction::Cancel;
            default: return core::SlotConflictAction::Cancel;
            }
        };
        opt.isCanceled = [this]() { return cancelRequested_.load(); };
        opt.shouldAbort = [this, drv]() { return abortRequested_.load() || !QDir(drv).exists(); };
        opt.failedNames = &failed;
        const int bankCount = selectedBanks.size();
        for (int bi = 0; bi < bankCount; ++bi) {
            if (cancelRequested_.load() || abortRequested_.load()) break;
            const int basePct = bankCount > 0 ? (bi * 100) / bankCount : 0;
            QMetaObject::invokeMethod(
                this,
                [this, basePct]() {
                    progressBar_->setValue(basePct);
                    progressLabel_->setText(QStringLiteral("Recebendo do KORG... %1%").arg(basePct));
                },
                Qt::QueuedConnection);
            const QList<core::ImportedStyleEntry> got = core::receiveBankFromDrive(
                selectedBanks.at(bi), selectedEntries.at(bi), opt);
            totalImported += got.size();
            for (const core::ImportedStyleEntry& e : got) names.append(e.styleName);
        }
        const bool canceled = cancelRequested_.load() || abortRequested_.load();
        QMetaObject::invokeMethod(
            this,
            [this, totalImported, names, failed, userIdx, slotIdx, slotName, canceled]() {
                onWorkerDoneReceive(totalImported, names, failed, userIdx, slotIdx, slotName, canceled);
            },
            Qt::QueuedConnection);
    });
    connect(worker_, &QThread::finished, worker_, &QObject::deleteLater);
    worker_->start();
}

void KorgUsbTransferDialog::applyReplaceMode() {
    replaceMode_ = true;
    if (prefill_.userIndex >= 0 && prefill_.userIndex < 10) recvUserCombo_->setCurrentIndex(prefill_.userIndex);
    refreshRecvSlots();
    if (prefill_.slotIndex >= 0 && prefill_.slotIndex < 16) recvSlotCombo_->setCurrentIndex(prefill_.slotIndex);
    recvUserCombo_->setEnabled(false);
    recvSlotCombo_->setEnabled(false);
    recvBanksList_->setSelectionMode(QAbstractItemView::SingleSelection);
    recvStartBtn_->setText(QStringLiteral("Substituir"));
    recvInfoLabel_->setText(
        QStringLiteral("Substituir a posicao %1 do Slot %2 (%3).\n"
                       "Escolha o ritmo do drive que ocupa essa posicao.\n"
                       "O nome do arquivo nao muda; o conteudo atual vai para backup datado.")
            .arg(prefill_.absSlot + 1)
            .arg(prefill_.slotIndex + 1)
            .arg(QFileInfo(prefill_.styleFilePath).fileName()));
}

void KorgUsbTransferDialog::populateReplaceList() {
    recvBanksList_->clear();
    replaceChoices_.clear();
    int preselect = -1;
    for (int bi = 0; bi < recvBanks_.size(); ++bi) {
        if (!recvBanks_.at(bi).readable) continue;
        const QList<core::SetStyleEntry> entries = recvBankEntries_.value(bi);
        for (int ei = 0; ei < entries.size(); ++ei) {
            const core::SetStyleEntry& e = entries.at(ei);
            const int flat = replaceChoices_.size();
            replaceChoices_.append(qMakePair(bi, ei));
            recvBanksList_->addItem(QStringLiteral("%1 - %2  (banco %3, ritmo %4)")
                                        .arg(recvBanks_.at(bi).styFileName)
                                        .arg(e.styleName)
                                        .arg(e.bankName)
                                        .arg(e.internalIndex));
            if (preselect < 0 && prefill_.internalIndex >= 0 && e.internalIndex == prefill_.internalIndex &&
                e.bankName.compare(prefill_.bankName, Qt::CaseInsensitive) == 0) {
                preselect = flat;
            }
        }
    }
    if (preselect >= 0) recvBanksList_->setCurrentRow(preselect);
}

void KorgUsbTransferDialog::onReplaceClicked() {
    if (busy_) return;
    if (canTransferNow_ && !canTransferNow_()) {
        refreshLockState();
        return;
    }
    recvErrorLabel_->clear();
    const QString driveRoot = recvDriveCombo_->currentData().toString();
    if (driveRoot.isEmpty() || !QDir(driveRoot).exists()) {
        recvErrorLabel_->setText(
            QStringLiteral("KORG não encontrado como drive. Ligue o cabo e no KORG: Media > USB > Enable."));
        return;
    }
    const int userIdx = prefill_.userIndex;
    const int slotIdx = prefill_.slotIndex;
    if (userIdx < 0 || userIdx > 9 || slotIdx < 0 || slotIdx > 15 || prefill_.styleFilePath.isEmpty()) {
        recvErrorLabel_->setText(QStringLiteral("Posicao de destino invalida."));
        return;
    }
    const int row = recvBanksList_->currentRow();
    if (row < 0 || row >= replaceChoices_.size()) {
        recvErrorLabel_->setText(QStringLiteral("Escolha o ritmo do drive que vai ocupar a posicao."));
        return;
    }
    const QPair<int, int> choice = replaceChoices_.at(row);
    const core::SetStyleEntry entry = recvBankEntries_.value(choice.first).value(choice.second);
    const QString targetName = QFileInfo(prefill_.styleFilePath).fileName();
    const QString slotDir = QStringLiteral("%1/imports/styles/user_%2/slot_%3")
                                .arg(projectRoot_)
                                .arg(userIdx + 1)
                                .arg(slotIdx + 1);
    if (!QFile::exists(QDir(slotDir).filePath(targetName))) {
        recvErrorLabel_->setText(QStringLiteral("A posicao %1 nao existe mais no Slot %2.")
                                     .arg(prefill_.absSlot + 1)
                                     .arg(slotIdx + 1));
        return;
    }
    const auto answer = QMessageBox::question(
        this, QStringLiteral("Substituir ritmo"),
        QStringLiteral("Substituir a posicao %1 (%2) do Slot %3 pelo ritmo \"%4\" do banco %5?\n"
                       "O conteudo atual vai para backup datado antes da troca.")
            .arg(prefill_.absSlot + 1)
            .arg(targetName)
            .arg(slotIdx + 1)
            .arg(entry.styleName, entry.bankName));
    if (answer != QMessageBox::Yes) return;

    busy_ = true;
    cancelRequested_.store(false);
    abortRequested_.store(false);
    lastPageBeforeProgress_ = kRecv;
    activeDriveRoot_ = driveRoot;
    abortReason_.clear();
    showPage(kProgress);
    progressLabel_->setText(QStringLiteral("Substituindo a posicao..."));
    progressBar_->setRange(0, 100);
    progressBar_->setValue(0);
    progressCancelBtn_->setEnabled(true);

    const QString srcPath = entry.sourceFilePath;
    const QString srcStyleName = entry.styleName;
    const QString srcBankName = entry.bankName;
    const int srcInternal = entry.internalIndex;
    const int srcBpm = entry.bpm;
    const QString projRoot = projectRoot_;
    const int absSlot = prefill_.absSlot;
    worker_ = QThread::create([this, srcPath, srcStyleName, srcBankName, srcInternal, srcBpm, userIdx, slotIdx,
                               targetName, projRoot, absSlot, driveRoot]() {
        const core::TransferResult r = core::replaceStyleFromDrive(
            srcPath, srcInternal, srcStyleName, srcBankName, srcBpm, userIdx, slotIdx, targetName, projRoot,
            [this](qint64 done, qint64 total) {
                const int pct = total > 0 ? static_cast<int>((done * 100) / total) : 0;
                QMetaObject::invokeMethod(
                    this, [this, pct]() { progressBar_->setValue(pct); }, Qt::QueuedConnection);
            },
            [this]() { return cancelRequested_.load(); },
            [this, drv = driveRoot]() { return abortRequested_.load() || !QDir(drv).exists(); });
        QMetaObject::invokeMethod(
            this, [this, r, userIdx, slotIdx, absSlot, targetName]() {
                onWorkerDoneReplace(r, userIdx, slotIdx, absSlot, targetName);
            },
            Qt::QueuedConnection);
    });
    connect(worker_, &QThread::finished, worker_, &QObject::deleteLater);
    worker_->start();
}

void KorgUsbTransferDialog::onWorkerDoneReplace(const core::TransferResult& r, int userIdx, int slotIdx,
                                                int absSlot, const QString& targetName) {
    finishWorker();
    recordInterruptReason(!r.ok && (r.canceled || abortRequested_.load()));
    if (r.ok) {
        doneLabel_->setText(
            QStringLiteral("OK - posicao %1 do Slot %2 substituida: %3\n"
                           "Backup datado criado em imports/styles/_backups antes da troca.\n"
                           "Posicao e nome do arquivo mantidos; o browser foi atualizado.")
                .arg(absSlot + 1)
                .arg(slotIdx + 1)
                .arg(targetName));
        emit itemReplaced(userIdx, slotIdx, absSlot);
        showPage(kDone);
        return;
    }
    const bool aborted = !abortReason_.isEmpty();
    showPage(kRecv);
    if (aborted) {
        recvErrorLabel_->setText(abortReason_ + QStringLiteral(" Posicao anterior mantida."));
    } else if (r.canceled) {
        recvErrorLabel_->setText(QStringLiteral("Substituicao cancelada. Posicao anterior mantida."));
    } else {
        recvErrorLabel_->setText(r.error.isEmpty()
                                     ? QStringLiteral("Falha ao substituir a posicao.")
                                     : r.error + QStringLiteral(" Posicao anterior mantida."));
    }
}

void KorgUsbTransferDialog::onWorkerDoneReceive(int importedCount, const QStringList& names,
                                                const QStringList& failed, int userIdx, int slotIdx,
                                                const QString& slotName, bool canceled) {
    finishWorker();
    recordInterruptReason(canceled);
    const bool aborted = !abortReason_.isEmpty();
    if (importedCount > 0) {
        QString nameList;
        const int maxShow = 12;
        for (int i = 0; i < names.size() && i < maxShow; ++i) {
            if (i) nameList += QStringLiteral(", ");
            nameList += names.at(i);
        }
        if (names.size() > maxShow) nameList += QStringLiteral("...");
        QString text;
        if (canceled) {
            text = aborted ? abortReason_ + QStringLiteral("\n")
                           : QStringLiteral("Transferencia cancelada parcialmente.\n");
        }
        text += QStringLiteral("OK - %1 ritmo(s) recebido(s) para User U%2 - Slot %3 - %4\n%5")
                    .arg(importedCount)
                    .arg(userIdx + 1)
                    .arg(slotIdx + 1)
                    .arg(slotName, nameList);
        if (!failed.isEmpty()) {
            text += QStringLiteral("\nNao recebidos (%1): %2.").arg(failed.size()).arg(failed.join(QStringLiteral(", ")));
        }
        doneLabel_->setText(text);
        emit browserRefreshRequested(userIdx, slotIdx);
        showPage(kDone);
    } else if (canceled) {
        showPage(kRecv);
        recvErrorLabel_->setText(aborted ? abortReason_ : QStringLiteral("Transferência cancelada."));
    } else {
        showPage(kRecv);
        QString msg = QStringLiteral("Nenhum ritmo recebido (banco ilegivel ou falha ao copiar).");
        if (!failed.isEmpty()) {
            msg += QStringLiteral(" Falharam: %1.").arg(failed.join(QStringLiteral(", ")));
        }
        recvErrorLabel_->setText(msg);
    }
}

void KorgUsbTransferDialog::recordInterruptReason(bool interrupted) {
    if (!interrupted || !abortReason_.isEmpty()) return;
    if (!activeDriveRoot_.isEmpty() && !QDir(activeDriveRoot_).exists()) {
        abortReason_ = QStringLiteral("O drive do KORG saiu durante a transferência. Nada parcial foi mantido.");
    }
}

void KorgUsbTransferDialog::finishWorker() {
    busy_ = false;
    worker_ = nullptr; // QObject auto-delete no finished
}

} // namespace prosound::ui
