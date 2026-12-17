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
    void trackMuted(int trackId, bool muted);  ///< Fase 2: mixer do estilo (0=Drum .. 7=Acc5)
    void bpmChanged(int bpm);
    void octaveChanged(int octave);
    void transposeChanged(int transpose);

private:
    QDial* valueDial_{nullptr};
    QLabel* octaveLabel_{nullptr};
    QLabel* transposeLabel_{nullptr};
    int octave_{0};
    int transpose_{0};
};

} // namespace prosound::ui
