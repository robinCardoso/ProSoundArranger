#pragma once

#include <QWidget>
#include <array>

class QDial;
class QPushButton;
class QLabel;

namespace prosound::ui {

class PadsAuxPanel : public QWidget {
    Q_OBJECT

public:
    explicit PadsAuxPanel(QWidget* parent = nullptr);

    /// Alvo do VALUE (encoder contextual, como no KORG): o dial edita o item focado.
    enum class ValueTarget {
        None = 0,
        Bpm,
        Balance,
        Master,
        Octave,
        Transpose,
        MixerChannel
    };
    Q_ENUM(ValueTarget)

    void setBpmValue(int bpm);
    ValueTarget valueTarget() const noexcept { return valueTarget_; }
    int valueTargetMixerChannel() const noexcept { return valueTargetMixerChannel_; }
    void setValueTarget(ValueTarget target, int mixerChannel = -1);
    void setValueDialValue(int value);
    QString valueTargetName() const;
    QLabel* bpmLabel() const noexcept { return bpmLabel_; }
    QLabel* balanceLabel() const noexcept { return balanceLabel_; }
    QLabel* masterLabel() const noexcept { return masterLabel_; }
    QLabel* octaveLabel() const noexcept { return octaveLabel_; }
    QLabel* transposeLabel() const noexcept { return transposeLabel_; }

    QDial* valueDial() const noexcept { return valueDial_; }
    QDial* balanceDial() const noexcept { return balanceDial_; }
    QDial* masterDial() const noexcept { return masterDial_; }
    QPushButton* bassInvButton() const noexcept { return bassInvBtn_; }
    QPushButton* manualBassButton() const noexcept { return manualBassBtn_; }
    QPushButton* tempoLockButton() const noexcept { return tempoLockBtn_; }
    QPushButton* snapshotButton() const noexcept { return snapshotBtn_; }
    QPushButton* styleChangeButton() const noexcept { return styleChangeBtn_; }
    QPushButton* stsButton(int index) const noexcept {
        return (index >= 0 && index < 4) ? stsBtns_[static_cast<std::size_t>(index)] : nullptr;
    }

signals:
    void padTriggered(int padIndex, const QString& padName);
    void bpmChanged(int bpm);
    void valueTargetChanged(PadsAuxPanel::ValueTarget target, int mixerChannel);
    void mixerValueChanged(int channel0To15, int value0To127);
    void balanceChanged(int valueMinus64ToPlus64);
    void masterVolumeChanged(int value0To127);
    void octaveChanged(int octave);
    void transposeChanged(int transpose);
    void bassInversionToggled(bool enabled);
    void manualBassToggled(bool enabled);
    void stsSelected(int index0To3);
    void tempoLockToggled(bool enabled);
    void snapshotToggled(bool enabled);
    void styleChangeRequested();

private:
    QDial* valueDial_{nullptr};
    QLabel* octaveLabel_{nullptr};
    QLabel* transposeLabel_{nullptr};
    QDial* balanceDial_{nullptr};
    QDial* masterDial_{nullptr};
    QLabel* bpmLabel_{nullptr};
    QLabel* balanceLabel_{nullptr};
    QLabel* masterLabel_{nullptr};
    int octave_{0};
    int transpose_{0};
    ValueTarget valueTarget_{ValueTarget::None};
    int valueTargetMixerChannel_{-1};
    int bpm_{120};
    QPushButton* bassInvBtn_{nullptr};
    QPushButton* manualBassBtn_{nullptr};
    QPushButton* tempoLockBtn_{nullptr};
    QPushButton* snapshotBtn_{nullptr};
    QPushButton* styleChangeBtn_{nullptr};
    std::array<QPushButton*, 4> stsBtns_{};

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
};

} // namespace prosound::ui
