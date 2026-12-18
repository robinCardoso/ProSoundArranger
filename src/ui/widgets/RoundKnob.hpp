#pragma once

#include <QDial>

namespace prosound::ui {

/// Dial redondo com tema escuro (trilho + arco ativo + ticks + ponteiro), usado em
/// VALUE, BALANCE e MASTER para visual unificado. API igual a QDial (setRange/setValue/valueChanged...).
class RoundKnob : public QDial {
    Q_OBJECT

public:
    explicit RoundKnob(QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;
};

} // namespace prosound::ui
