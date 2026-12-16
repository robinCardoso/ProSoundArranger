#pragma once

#include "midi/MidiSecurityTypes.hpp"

#include <QDialog>
#include <QString>

class QLabel;
class QPushButton;

namespace prosound::ui {

class DeviceVerificationDialog : public QDialog {
    Q_OBJECT

public:
    explicit DeviceVerificationDialog(midi::DeviceVerificationState state,
                                      const QString& portName,
                                      QWidget* parent = nullptr);

    void setVerificationState(midi::DeviceVerificationState state, const QString& portName);

signals:
    void retestRequested();

private:
    QLabel* stateLabel_{nullptr};
    QLabel* portLabel_{nullptr};
    QLabel* mfgLabel_{nullptr};
    QPushButton* retestButton_{nullptr};
};

} // namespace prosound::ui
