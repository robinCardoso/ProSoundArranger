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

    auto* root = new QVBoxLayout(this);
    root->setSpacing(10);
    root->setContentsMargins(16, 16, 16, 16);

    liveRadio_ = new QRadioButton(QStringLiteral("LiveShow (Ao Vivo)"), this);
    auto* liveDesc = new QLabel(
        QStringLiteral("Bloqueia estritamente comandos Draft e Deprecated. Apenas comandos Verified são enviados."),
        this);
    liveDesc->setWordWrap(true);
    liveDesc->setContentsMargins(20, 0, 0, 0);
    liveDesc->setProperty("tone", QStringLiteral("secondary"));

    labRadio_ = new QRadioButton(QStringLiteral("Laboratory (Laboratório)"), this);
    auto* labDesc = new QLabel(
        QStringLiteral("Permite envio de comandos Draft para testes e captura de evidências no log."),
        this);
    labDesc->setWordWrap(true);
    labDesc->setContentsMargins(20, 0, 0, 0);
    labDesc->setProperty("tone", QStringLiteral("warn"));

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
