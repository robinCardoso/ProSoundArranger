#pragma once

#include <QFrame>
#include <QVector>
#include <array>

class QPushButton;
class QTimer;

namespace prosound::ui {

class RhythmStrip : public QFrame {
    Q_OBJECT

public:
    explicit RhythmStrip(QWidget* parent = nullptr);

    /// Habilita/desabilita os controles do ritmo (START/STOP, secoes, SYNC,
    /// AUTO FILL, BREAK). Sem ritmo selecionado tudo fica desabilitado.
    void setStyleLoaded(bool loaded);

    /// Modo Korg: os botoes de secao passam a emitir elementSelected(id) (ids do
    /// KorgStyleElementId 0..14) e a obter estado de ativo/pendente. Em modo
    /// Yamaha (false) o comportamento antigo (variationSelected/fillTriggered) fica.
    void setKorgElementMode(bool on);

    /// Disponibilidade por elemento (tamanho 15, index == ordinal do
    /// KorgStyleElementId). Elemento sem dados -> botao desabilitado + LED cinza.
    void setElementAvailability(const QVector<bool>& availableByElement);

    /// Elemento ATIVO (aceso) e AGENDADO (pisca ate a virada). id=-1 limpa.
    void setActiveElement(int elementId);
    void setPendingElement(int elementId);

signals:
    void variationSelected(int variationIndex, bool autoFillEnabled);
    void fillTriggered(int fillNumber);
    void playToggled(bool playing);
    void sectionLabelRequested(const QString& text);
    void accompToggled(bool enabled);
    void syncStartToggled(bool enabled);
    void syncStopToggled(bool enabled);
    void fadeRequested();
    void tapResetRequested();
    void elementSelected(int elementId); ///< id KorgStyleElementId (0..14)

public:
    QPushButton* accompButton() const noexcept { return accompButton_; }
    QPushButton* startStopButton() const noexcept { return startStopButton_; }
    QPushButton* syncStartButton() const noexcept { return syncStartButton_; }
    QPushButton* syncStopButton() const noexcept { return syncStopButton_; }
    QPushButton* fadeButton() const noexcept { return fadeButton_; }
    QPushButton* tapResetButton() const noexcept { return tapResetButton_; }
    QPushButton* autoFillButton() const noexcept { return autoFillButton_; }
    bool autoFillEnabled() const noexcept;
    QPushButton* introButton(int i) const noexcept { return (i >= 0 && i < 3) ? introButtons_[i] : nullptr; }
    QPushButton* mainButton(int i) const noexcept { return (i >= 0 && i < 4) ? mainButtons_[i] : nullptr; }
    QPushButton* fillButton(int i) const noexcept { return (i >= 0 && i < 4) ? fillButtons_[i] : nullptr; }
    QPushButton* breakButton() const noexcept { return breakButton_; }
    QPushButton* endingButton(int i) const noexcept { return (i >= 0 && i < 3) ? endingButtons_[i] : nullptr; }

private:
    struct SectionButton {
        int elementId{0};
        QPushButton* button{nullptr};
        bool checkable{false};
    };

    void refreshSectionVisuals();
    void applyBlinkTick();

    std::array<QPushButton*, 3> introButtons_{};
    std::array<QPushButton*, 4> mainButtons_{};
    QPushButton* autoFillButton_{nullptr};
    std::array<QPushButton*, 4> fillButtons_{};
    QPushButton* breakButton_{nullptr};
    std::array<QPushButton*, 3> endingButtons_{};
    QPushButton* syncStartButton_{nullptr};
    QPushButton* syncStopButton_{nullptr};
    QPushButton* accompButton_{nullptr};
    QPushButton* startStopButton_{nullptr};
    QPushButton* fadeButton_{nullptr};
    QPushButton* tapResetButton_{nullptr};

    QVector<SectionButton> sectionButtons_;
    QTimer* blinkTimer_{nullptr};
    bool korgMode_{false};
    bool loaded_{false};
    bool blinkOn_{false};
    int activeElem_{-1};
    int pendingElem_{-1};
    QVector<bool> elementAvail_; ///< 15
};

} // namespace prosound::ui
