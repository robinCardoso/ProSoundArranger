#include "DeviceVerificationDialog.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

namespace prosound::ui {

DeviceVerificationDialog::DeviceVerificationDialog(midi::DeviceVerificationState state,
                                                   const QString& portName,
                                                   QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("Verificação do Teclado MIDI"));
    setModal(true);
    setMinimumWidth(380);

    auto* root = new QVBoxLayout(this);
    root->setSpacing(10);
    root->setContentsMargins(16, 16, 16, 16);

    stateLabel_ = new QLabel(this);
    stateLabel_->setObjectName(QStringLiteral("deviceStateLabel"));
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

    auto setVerifyState = [this](const char* prop) {
        stateLabel_->setProperty("verifyState", QString::fromLatin1(prop));
        stateLabel_->style()->unpolish(stateLabel_);
        stateLabel_->style()->polish(stateLabel_);
    };

    switch (state) {
        case midi::DeviceVerificationState::Disconnected:
            stateLabel_->setText(QStringLiteral("Estado: Desconectado"));
            setVerifyState("disconnected");
            mfgLabel_->setText(QStringLiteral("Fabricante: ---"));
            retestButton_->setEnabled(false);
            break;
        case midi::DeviceVerificationState::PortOpenUnverified:
            stateLabel_->setText(QStringLiteral("Estado: Porta Aberta - Não Verificado"));
            setVerifyState("unverified");
            mfgLabel_->setText(QStringLiteral("Fabricante: Aguardando resposta (0x42 KORG)"));
            retestButton_->setEnabled(true);
            break;
        case midi::DeviceVerificationState::VerifiedKorgGeneric:
            stateLabel_->setText(QStringLiteral("Estado: KORG Verificado"));
            setVerifyState("verified");
            mfgLabel_->setText(QStringLiteral("Fabricante: 0x42 (KORG)"));
            retestButton_->setEnabled(true);
            break;
        case midi::DeviceVerificationState::VerifiedKorgPa700:
            stateLabel_->setText(QStringLiteral("Estado: KORG Pa700 Verificado"));
            setVerifyState("verified");
            mfgLabel_->setText(QStringLiteral("Fabricante: 0x42 (KORG Pa700)"));
            retestButton_->setEnabled(true);
            break;
        case midi::DeviceVerificationState::VerifiedKorgPa4X:
            stateLabel_->setText(QStringLiteral("Estado: KORG Pa4X Verificado"));
            setVerifyState("verified");
            mfgLabel_->setText(QStringLiteral("Fabricante: 0x42 (KORG Pa4X)"));
            retestButton_->setEnabled(true);
            break;
    }
}

} // namespace prosound::ui
