#include "OperationModeDialog.hpp"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

namespace prosound::ui {

OperationModeDialog::OperationModeDialog(midi::OperationMode currentMode, QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("Modo de Operação MIDI"));
    setModal(true);
    setMinimumWidth(400);
    setStyleSheet(QStringLiteral(
        "QDialog { background-color: #1c2026; color: #e6e8ec; }"
        "QRadioButton { color: #e6e8ec; font-weight: bold; font-size: 12px; }"
        "QPushButton { background-color: #2e333d; color: #e6e8ec; border: 1px solid #3e4552; "
        "border-radius: 4px; padding: 6px 14px; }"
        "QPushButton:hover { background-color: #3a404d; }"));

    auto* root = new QVBoxLayout(this);
    root->setSpacing(10);
    root->setContentsMargins(16, 16, 16, 16);

    liveRadio_ = new QRadioButton(QStringLiteral("LiveShow (Ao Vivo)"), this);
    auto* liveDesc = new QLabel(
        QStringLiteral("Bloqueia estritamente comandos Draft e Deprecated. Apenas comandos Verified são enviados."),
        this);
    liveDesc->setWordWrap(true);
    liveDesc->setStyleSheet(QStringLiteral("color: #b0bec5; margin-left: 20px;"));

    labRadio_ = new QRadioButton(QStringLiteral("Laboratory (Laboratório)"), this);
    auto* labDesc = new QLabel(
        QStringLiteral("Permite envio de comandos Draft para testes e captura de evidências no log."),
        this);
    labDesc->setWordWrap(true);
    labDesc->setStyleSheet(QStringLiteral("color: #ffd54f; margin-left: 20px;"));

    if (currentMode == midi::OperationMode::Laboratory) {
        labRadio_->setChecked(true);
    } else {
        liveRadio_->setChecked(true);
    }

    root->addWidget(liveRadio_);
    root->addWidget(liveDesc);
    root->addWidget(labRadio_);
    root->addWidget(labDesc);

    auto* buttons = new QHBoxLayout();
    buttons->addStretch();
    auto* cancelBtn = new QPushButton(QStringLiteral("Cancelar"), this);
    auto* applyBtn = new QPushButton(QStringLiteral("Aplicar"), this);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(applyBtn, &QPushButton::clicked, this, &QDialog::accept);
    buttons->addWidget(cancelBtn);
    buttons->addWidget(applyBtn);
    root->addLayout(buttons);
}

midi::OperationMode OperationModeDialog::selectedMode() const noexcept {
    return (labRadio_ && labRadio_->isChecked())
        ? midi::OperationMode::Laboratory
        : midi::OperationMode::LiveShow;
}

} // namespace prosound::ui
