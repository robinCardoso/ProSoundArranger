#pragma once

#include <QString>

namespace prosound::ui {

/// Resolves and loads `assets/styles/prosound_dark.qss`, expands `@token`
/// variables declared at the top of the file, and applies the stylesheet to
/// QApplication.
class ThemeLoader {
public:
    static QString resolveThemePath();
    static QString loadAndExpandQss(const QString& filePath, QString* errorOut = nullptr);
    static bool applyDarkTheme(QString* loadedPathOut = nullptr, QString* errorOut = nullptr);
};

} // namespace prosound::ui
