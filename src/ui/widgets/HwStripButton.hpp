#pragma once

#include <QWidget>

class QFrame;
class QLabel;
class QPushButton;

namespace prosound::ui {

/// Botao no padrao da barra inferior (RhythmStrip): label acima (hwStripLabel)
/// + botao escuro (hwStripBtn) com LED (hwLed, ledRole/ledOn).
/// Use Toggle (LED fica aceso quando checked) ou Momentary (LED aceso enquanto pressionado).
class HwStripButton : public QWidget {
    Q_OBJECT

public:
    enum class Mode { Toggle, Momentary };

    explicit HwStripButton(const QString& text, const QString& ledColor,
                           Mode mode = Mode::Momentary, QWidget* parent = nullptr);

    QPushButton* button() const noexcept { return btn_; }
    Mode mode() const noexcept { return mode_; }
    bool isChecked() const noexcept;

    /// Atualiza o estado sem emitir sinais do botao (ex.: restore de MEMORY).
    void setChecked(bool on);
    /// Habilita/desabilita (estado cinza do QSS) e apaga o LED quando indisponivel.
    void setAvailable(bool available);

signals:
    void toggled(bool checked);
    void clicked();

private:
    Mode mode_{Mode::Momentary};
    QLabel* label_{nullptr};
    QPushButton* btn_{nullptr};
    QFrame* led_{nullptr};
};

} // namespace prosound::ui
