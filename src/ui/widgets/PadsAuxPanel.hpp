#pragma once

#include <QWidget>

class QDial;
class QLabel;

namespace prosound::ui {

class PadsAuxPanel : public QWidget {
    Q_OBJECT

public:
    explicit PadsAuxPanel(QWidget* parent = nullptr);

    void setBpmValue(int bpm);

signals:
    void padTriggered(int padIndex, const QString& padName);
    void bpmChanged(int bpm);
    void octaveChanged(int octave);
    void transposeChanged(int transpose);
    void syncStopToggled(bool enabled);
    void bassInversionToggled(bool enabled);
    void manualBassToggled(bool enabled);

private:
    QDial* valueDial_{nullptr};
    QLabel* octaveLabel_{nullptr};
    QLabel* transposeLabel_{nullptr};
    int octave_{0};
    int transpose_{0};
};

} // namespace prosound::ui
