#pragma once

#include <QFrame>
#include <array>

class QPushButton;

namespace prosound::ui {

/// Registration Memory bar (BANK / MEMORY / 1..10 / FREEZE).
/// O backend (gravacao/recall de slots e persistencia) fica no MainWindow;
/// este widget so emite os sinais correspondentes.
class RegistrationBar : public QFrame {
    Q_OBJECT

public:
    explicit RegistrationBar(QWidget* lcdReference = nullptr, QWidget* parent = nullptr);

    void setCurrentBank(int bank0To9);
    int currentBank() const noexcept { return currentBank_; }
    void setMemoryArmed(bool armed);
    bool memoryArmed() const noexcept;
    void setFreeze(bool frozen);
    bool freezeEnabled() const noexcept;
    void selectSlot(int slot0To9);
    int selectedSlot() const noexcept { return selectedSlot_; }

    QPushButton* memoryButton() const noexcept { return memoryBtn_; }
    QPushButton* freezeButton() const noexcept { return freezeBtn_; }
    QPushButton* slotButton(int slot0To9) const;

signals:
    void memoryToggled(bool armed);
    void freezeToggled(bool frozen);
    void slotTriggered(int slot0To9);
    void bankChanged(int bank0To9);
    void saveRequested();

private:
    QPushButton* memoryBtn_{nullptr};
    QPushButton* freezeBtn_{nullptr};
    std::array<QPushButton*, 10> slotBtns_{};
    int currentBank_{0};
    int selectedSlot_{-1};
};

} // namespace prosound::ui
