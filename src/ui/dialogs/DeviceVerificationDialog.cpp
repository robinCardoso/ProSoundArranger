#include "DeviceVerificationDialog.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace prosound::ui {

DeviceVerificationDialog::DeviceVerificationDialog(midi::DeviceVerificationState state,
                                                   const QString& portName,
                                                   QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("Verificação do Teclado MIDI"));
    setModal(true);
    setMinimumWidth(380);
    setStyleSheet(QStringLiteral(
        "QDialog { background-color: #1c2026; color: #e6e8ec; }"
        "QLabel { color: #e6e8ec; }"
        "QPushButton { background-color: #2e333d; color: #e6e8ec; border: 1px solid #3e4552; "
        "border-radius: 4px; padding: 6px 14px; }"
        "QPushButton:hover { background-color: #3a404d; }"
        "QPushButton:disabled { color: #607d8b; background-color: #181b20; }"));

    auto* root = new QVBoxLayout(this);
    root->setSpacing(10);
    root->setContentsMargins(16, 16, 16, 16);

    stateLabel_ = new QLabel(this);
    stateLabel_->setStyleSheet(QStringLiteral("font-weight: bold; font-size: 13px; padding: 6px; border-radius: 4px;"));
    root->addWidget(stateLabel_);

    portLabel_ = new QLabel(this);
    mfgLabel_ = new QLabel(this);
    root->addWidget(portLabel_);
    root->addWidget(mfgLabel_);

    auto* buttons = new QHBoxLayout();
    buttons->addStretch();

    retestButton_ = new QPushButton(QStringLiteral("Re-testar Identidade"), this);
    auto* closeBtn = new QPushButton(QStringLiteral("Fechar"), this);
    connect(retestButton_, &QPushButton::clicked, this, &DeviceVerificationDialog::retestRequested);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);

    buttons->addWidget(retestButton_);
    buttons->addWidget(closeBtn);
    root->addLayout(buttons);

    setVerificationState(state, portName);
}

void DeviceVerificationDialog::setVerificationState(midi::DeviceVerificationState state,
                                                    const QString& portName) {
    portLabel_->setText(QStringLiteral("Porta MIDI Out: %1")
                            .arg(portName.isEmpty() ? QStringLiteral("(nenhuma)") : portName));

    switch (state) {
        case midi::DeviceVerificationState::Disconnected:
            stateLabel_->setText(QStringLiteral("Estado: Desconectado"));
            stateLabel_->setStyleSheet(QStringLiteral(
                "font-weight: bold; font-size: 13px; padding: 6px; border-radius: 4px; "
                "background: #2b2f3a; color: #b0bec5;"));
            mfgLabel_->setText(QStringLiteral("Fabricante: ---"));
            retestButton_->setEnabled(false);
            break;
        case midi::DeviceVerificationState::PortOpenUnverified:
            stateLabel_->setText(QStringLiteral("Estado: Porta Aberta - Não Verificado"));
            stateLabel_->setStyleSheet(QStringLiteral(
                "font-weight: bold; font-size: 13px; padding: 6px; border-radius: 4px; "
                "background: #3d3118; color: #ffd54f;"));
            mfgLabel_->setText(QStringLiteral("Fabricante: Aguardando resposta (0x42 KORG)"));
            retestButton_->setEnabled(true);
            break;
        case midi::DeviceVerificationState::VerifiedKorgGeneric:
            stateLabel_->setText(QStringLiteral("Estado: KORG Verificado"));
            stateLabel_->setStyleSheet(QStringLiteral(
                "font-weight: bold; font-size: 13px; padding: 6px; border-radius: 4px; "
                "background: #183a28; color: #81c784;"));
            mfgLabel_->setText(QStringLiteral("Fabricante: 0x42 (KORG)"));
            retestButton_->setEnabled(true);
            break;
        case midi::DeviceVerificationState::VerifiedKorgPa700:
            stateLabel_->setText(QStringLiteral("Estado: KORG Pa700 Verificado"));
            stateLabel_->setStyleSheet(QStringLiteral(
                "font-weight: bold; font-size: 13px; padding: 6px; border-radius: 4px; "
                "background: #183a28; color: #81c784;"));
            mfgLabel_->setText(QStringLiteral("Fabricante: 0x42 (KORG Pa700)"));
            retestButton_->setEnabled(true);
            break;
        case midi::DeviceVerificationState::VerifiedKorgPa4X:
            stateLabel_->setText(QStringLiteral("Estado: KORG Pa4X Verificado"));
            stateLabel_->setStyleSheet(QStringLiteral(
                "font-weight: bold; font-size: 13px; padding: 6px; border-radius: 4px; "
                "background: #183a28; color: #81c784;"));
            mfgLabel_->setText(QStringLiteral("Fabricante: 0x42 (KORG Pa4X)"));
            retestButton_->setEnabled(true);
            break;
    }
}

} // namespace prosound::ui
