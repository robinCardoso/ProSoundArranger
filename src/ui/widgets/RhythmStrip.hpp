#pragma once

#include <QFrame>
#include <array>

class QPushButton;

namespace prosound::ui {

class RhythmStrip : public QFrame {
    Q_OBJECT

public:
    explicit RhythmStrip(QWidget* parent = nullptr);

signals:
    void variationSelected(int variationIndex, bool autoFillEnabled);
    void fillTriggered(int fillNumber);
    void playToggled(bool playing);
    void sectionLabelRequested(const QString& text);

private:
    std::array<QPushButton*, 3> introButtons_{};
    std::array<QPushButton*, 4> mainButtons_{};
    QPushButton* autoFillButton_{nullptr};
    std::array<QPushButton*, 4> fillButtons_{};
    QPushButton* breakButton_{nullptr};
    std::array<QPushButton*, 3> endingButtons_{};
    QPushButton* syncStartButton_{nullptr};
    QPushButton* startStopButton_{nullptr};
};

} // namespace prosound::ui
