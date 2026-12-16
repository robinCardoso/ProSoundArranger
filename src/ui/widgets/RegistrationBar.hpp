#pragma once

#include <QFrame>

namespace prosound::ui {

class RegistrationBar : public QFrame {
    Q_OBJECT

public:
    explicit RegistrationBar(QWidget* lcdReference = nullptr, QWidget* parent = nullptr);
};

} // namespace prosound::ui
