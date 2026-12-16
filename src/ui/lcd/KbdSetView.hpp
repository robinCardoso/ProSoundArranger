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
    void setClockText(const QString& text);
    void setSoundPartName(int partIndex, const QString& name);

signals:
    void styleBoxClicked();
    void soundPartClicked(int partIndex);

private:
    QLabel* styleStateLabel_{nullptr};
    QLabel* clockLabel_{nullptr};
    std::array<QLabel*, 4> partSoundLabels_{};
};

} // namespace prosound::ui
