#pragma once

#include <QWidget>

namespace prosound::ui {

class PadView : public QWidget {
    Q_OBJECT

public:
    explicit PadView(QWidget* parent = nullptr);
};

} // namespace prosound::ui
