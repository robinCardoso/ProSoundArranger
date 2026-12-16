#pragma once

#include <QWidget>

namespace prosound::ui {

class SplitView : public QWidget {
    Q_OBJECT

public:
    explicit SplitView(QWidget* parent = nullptr);

signals:
    void backRequested();
};

} // namespace prosound::ui
