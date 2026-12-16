#pragma once

#include <QWidget>
#include <array>

class QLabel;

namespace prosound::ui {

class KbdSetView : public QWidget {
    Q_OBJECT

public:
    explicit KbdSetView(QWidget* parent = nullptr);

    void setStyleStateText(const QString& text);
    void setBankAndMeterText(const QString& bankName, const QString& meterText);
    void setBeatIndicator(int beat1To4, int beatsPerBar = 4);
    void setClockProgress(int bar, int totalBars, int beat, const QString& varLabel);
    void setClockText(const QString& text);
    void setSoundPartName(int partIndex, const QString& name);

signals:
    void styleBoxClicked();
    void soundPartClicked(int partIndex);

private:
    QLabel* styleStateLabel_{nullptr};
    QLabel* bankLabel_{nullptr};
    QLabel* clockLabel_{nullptr};
    std::array<QLabel*, 4> beatBars_{};
    std::array<QLabel*, 4> partSoundLabels_{};
};

} // namespace prosound::ui
