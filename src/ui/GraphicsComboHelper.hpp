#pragma once

class QComboBox;
class QWidget;

namespace prosound::ui {

/// Installs a top-level QMenu popup filter on QComboBox widgets hosted inside
/// a QGraphicsScene / QGraphicsProxyWidget so dropdowns open reliably on Windows.
class GraphicsComboHelper {
public:
    static void installOnCombo(QComboBox* combo);
    static void installOnAllCombos(QWidget* root);
};

} // namespace prosound::ui
