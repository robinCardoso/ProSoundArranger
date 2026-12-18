#pragma once

#include <QColor>
#include <QHash>
#include <QList>
#include <QString>

namespace prosound::ui {

struct ThemeInfo {
    QString id;
    QString name;
    QString dirPath;
};

/// Resolves and loads themes from `assets/themes/<themeId>/` (`theme.json` +
/// `theme.qss`), expands `{{token}}` (and legacy `@token`) variables, exposes
/// active tokens via `color()` / `token()`, and falls back safely to
/// `assets/styles/prosound_dark.qss` if a theme is missing or invalid.
class ThemeLoader {
public:
    /// Legacy path resolver (`assets/styles/prosound_dark.qss`) kept for
    /// compatibility with callers resolving relative `../icons/` paths.
    static QString resolveThemePath();

    /// Resolves the directory `assets/themes/<themeId>`.
    static QString resolveThemeDir(const QString& themeId = QStringLiteral("prosound_dark"));

    /// Discovers all valid themes under `assets/themes/*/theme.json`.
    static QList<ThemeInfo> availableThemes();

    /// Loads a standalone QSS file and expands `@token` declarations.
    static QString loadAndExpandQss(const QString& filePath, QString* errorOut = nullptr);

    /// Loads `theme.json` + `theme.qss` from `themeDir` and expands tokens.
    static QString loadThemeFromDir(const QString& themeDir,
                                    QHash<QString, QString>* tokensOut = nullptr,
                                    QString* errorOut = nullptr);

    /// Applies the named theme to QApplication, falling back to the legacy
    /// `prosound_dark.qss` if loading fails.
    static bool applyTheme(const QString& themeId,
                           QString* loadedPathOut = nullptr,
                           QString* errorOut = nullptr);

    /// Applies the default `prosound_dark` theme.
    static bool applyDarkTheme(QString* loadedPathOut = nullptr, QString* errorOut = nullptr);

    /// Persists the chosen theme ID in `AppDataLocation/ui_settings.json`
    /// (or `overrideDir` for isolated tests).
    static bool saveThemePreference(const QString& themeId, const QString& overrideDir = QString());

    /// Loads the persisted theme ID (or `"prosound_dark"` if absent/invalid).
    static QString loadSavedThemeId(const QString& overrideDir = QString());

    /// Loads and applies the persisted theme on startup, falling back safely
    /// to `prosound_dark` if missing or broken.
    static bool applySavedTheme(QString* loadedPathOut = nullptr,
                                QString* errorOut = nullptr,
                                const QString& overrideDir = QString());

    /// Returns a token value from the currently loaded theme.
    static QString token(const QString& name, const QString& fallback = QString());

    /// Returns a QColor parsed from the active theme token (or `fallback`).
    static QColor color(const QString& tokenName, const QColor& fallback = QColor());

    /// Returns the ID of the currently active theme (or `"legacy_fallback"`).
    static QString currentThemeId();
};

} // namespace prosound::ui
