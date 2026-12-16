#pragma once

#include "midi/MidiSecurityTypes.hpp"

#include <QDialog>

class QRadioButton;

namespace prosound::ui {

class OperationModeDialog : public QDialog {
    Q_OBJECT

public:
    explicit OperationModeDialog(midi::OperationMode currentMode, QWidget* parent = nullptr);

    midi::OperationMode selectedMode() const noexcept;

private:
    QRadioButton* liveRadio_{nullptr};
    QRadioButton* labRadio_{nullptr};
};

} // namespace prosound::ui
