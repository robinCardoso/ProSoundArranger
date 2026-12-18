#include "ui/ThemeLoader.hpp"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>
#include <algorithm>
#include <utility>
#include <vector>

namespace prosound::ui {

namespace {

QHash<QString, QString>& activeTokens() {
    static QHash<QString, QString> s_tokens;
    return s_tokens;
}

QString& activeThemeIdStorage() {
    static QString s_themeId = QStringLiteral("prosound_dark");
    return s_themeId;
}

QString resolveRelativeAsset(const QString& rel) {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir::current().filePath(rel),
        QDir(appDir).filePath(QStringLiteral("../../") + rel),
        QDir(appDir).filePath(QStringLiteral("../") + rel),
        QDir(appDir).filePath(rel),
    };
    for (const QString& path : candidates) {
        const QString clean = QDir::cleanPath(path);
        if (QFile::exists(clean)) {
            return clean;
        }
    }
    return QDir::cleanPath(QDir(appDir).filePath(rel));
}

QString expandLegacyAtTokens(const QString& rawText, QHash<QString, QString>* tokensOut) {
    std::vector<std::pair<QString, QString>> tokens;
    QStringList bodyLines;
    static const QRegularExpression tokenDeclRe(R"(^\s*(@[A-Za-z0-9_-]+)\s*=\s*(.+?)\s*;\s*$)");

    const QStringList lines = rawText.split('\n');
    for (const QString& line : lines) {
        const QRegularExpressionMatch m = tokenDeclRe.match(line);
        if (m.hasMatch()) {
            const QString k = m.captured(1);
            const QString v = m.captured(2);
            tokens.emplace_back(k, v);
            if (tokensOut) {
                tokensOut->insert(k.mid(1), v);
            }
        } else {
            bodyLines.append(line);
        }
    }

    std::sort(tokens.begin(), tokens.end(), [](const auto& a, const auto& b) {
        return a.first.size() > b.first.size();
    });

    QString qss = bodyLines.join('\n');
    for (const auto& [name, value] : tokens) {
        qss.replace(name, value);
    }
    return qss;
}

} // namespace

QString ThemeLoader::resolveThemePath() {
    return resolveRelativeAsset(QStringLiteral("assets/styles/prosound_dark.qss"));
}

QString ThemeLoader::resolveThemeDir(const QString& themeId) {
    const QString safeId = themeId.isEmpty() ? QStringLiteral("prosound_dark") : themeId;
    const QString rel = QStringLiteral("assets/themes/") + safeId;
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir::current().filePath(rel),
        QDir(appDir).filePath(QStringLiteral("../../") + rel),
        QDir(appDir).filePath(QStringLiteral("../") + rel),
        QDir(appDir).filePath(rel),
    };
    for (const QString& path : candidates) {
        const QString clean = QDir::cleanPath(path);
        if (QDir(clean).exists()) {
            return clean;
        }
    }
    return QDir::cleanPath(QDir(appDir).filePath(rel));
}

QList<ThemeInfo> ThemeLoader::availableThemes() {
    QList<ThemeInfo> result;
    const QString rootPath = resolveThemeDir(QStringLiteral("prosound_dark"));
    const QDir themesRoot(QFileInfo(rootPath).absolutePath());
    if (!themesRoot.exists()) {
        return result;
    }

    const QStringList subdirs = themesRoot.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& sub : subdirs) {
        const QString dirPath = themesRoot.filePath(sub);
        QFile jf(QDir(dirPath).filePath(QStringLiteral("theme.json")));
        if (!jf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            continue;
        }
        QJsonParseError err{};
        const QJsonDocument doc = QJsonDocument::fromJson(jf.readAll(), &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            continue;
        }
        const QJsonObject obj = doc.object();
        if (obj.value(QStringLiteral("tokens")).toObject().isEmpty()) {
            continue;
        }
        ThemeInfo info;
        info.id = obj.value(QStringLiteral("id")).toString(sub);
        info.name = obj.value(QStringLiteral("name")).toString(info.id);
        info.dirPath = dirPath;
        result.append(info);
    }

    // Garante prosound_dark primeiro na lista.
    std::stable_sort(result.begin(), result.end(), [](const ThemeInfo& a, const ThemeInfo& b) {
        if (a.id == QLatin1String("prosound_dark")) return true;
        if (b.id == QLatin1String("prosound_dark")) return false;
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return result;
}

QString ThemeLoader::loadAndExpandQss(const QString& filePath, QString* errorOut) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorOut) {
            *errorOut = QString("Não foi possível abrir tema: %1 (%2)").arg(filePath, file.errorString());
        }
        return {};
    }

    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);
    return expandLegacyAtTokens(in.readAll(), nullptr);
}

QString ThemeLoader::loadThemeFromDir(const QString& themeDir,
                                      QHash<QString, QString>* tokensOut,
                                      QString* errorOut) {
    const QDir dir(themeDir);
    const QString jsonPath = dir.filePath(QStringLiteral("theme.json"));
    QFile jsonFile(jsonPath);
    if (!jsonFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorOut) {
            *errorOut = QString("Não foi possível abrir theme.json: %1 (%2)")
                            .arg(jsonPath, jsonFile.errorString());
        }
        return {};
    }

    QJsonParseError parseErr{};
    const QJsonDocument doc = QJsonDocument::fromJson(jsonFile.readAll(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut) {
            *errorOut = QString("theme.json inválido em %1: %2").arg(jsonPath, parseErr.errorString());
        }
        return {};
    }

    const QJsonObject root = doc.object();
    const QJsonObject tokensObj = root.value(QStringLiteral("tokens")).toObject();
    if (tokensObj.isEmpty()) {
        if (errorOut) {
            *errorOut = QString("theme.json sem objeto 'tokens' válido: %1").arg(jsonPath);
        }
        return {};
    }

    QHash<QString, QString> parsedTokens;
    std::vector<std::pair<QString, QString>> sortedTokens;
    sortedTokens.reserve(tokensObj.size() + 2);
    for (auto it = tokensObj.constBegin(); it != tokensObj.constEnd(); ++it) {
        const QString val = it.value().toString();
        parsedTokens.insert(it.key(), val);
        sortedTokens.emplace_back(QStringLiteral("{{") + it.key() + QStringLiteral("}}"), val);
    }

    // Asset paths resolvidos por tema (com fallback para assets/icons/)
    auto resolveThemeIcon = [&dir](const QString& iconName) -> QString {
        const QString themed = dir.filePath(QStringLiteral("icons/") + iconName);
        if (QFile::exists(themed)) {
            return QDir::fromNativeSeparators(QDir::cleanPath(themed));
        }
        return QDir::fromNativeSeparators(resolveRelativeAsset(QStringLiteral("assets/icons/") + iconName));
    };
    const QString usbCheckPath = resolveThemeIcon(QStringLiteral("usb_check.png"));
    parsedTokens.insert(QStringLiteral("asset.usb_check"), usbCheckPath);
    sortedTokens.emplace_back(QStringLiteral("{{asset.usb_check}}"), usbCheckPath);

    QString qssPath = dir.filePath(QStringLiteral("theme.qss"));
    if (!QFile::exists(qssPath)) {
        const QString baseDir = resolveThemeDir(QStringLiteral("prosound_dark"));
        const QString baseQss = QDir(baseDir).filePath(QStringLiteral("theme.qss"));
        if (QFile::exists(baseQss)) {
            qssPath = baseQss;
        }
    }

    QFile qssFile(qssPath);
    if (!qssFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorOut) {
            *errorOut = QString("Não foi possível abrir theme.qss: %1 (%2)")
                            .arg(qssPath, qssFile.errorString());
        }
        return {};
    }

    QTextStream qssIn(&qssFile);
    qssIn.setEncoding(QStringConverter::Utf8);
    QString qss = expandLegacyAtTokens(qssIn.readAll(), &parsedTokens);

    std::sort(sortedTokens.begin(), sortedTokens.end(), [](const auto& a, const auto& b) {
        return a.first.size() > b.first.size();
    });
    for (const auto& [placeholder, value] : sortedTokens) {
        qss.replace(placeholder, value);
    }

    static const QRegularExpression unresolvedRe(R"(\{\{[A-Za-z0-9_.-]+\}\})");
    const QRegularExpressionMatch unresolved = unresolvedRe.match(qss);
    if (unresolved.hasMatch()) {
        if (errorOut) {
            *errorOut = QString("Token não resolvido em %1: %2").arg(qssPath, unresolved.captured(0));
        }
        return {};
    }

    if (tokensOut) {
        *tokensOut = std::move(parsedTokens);
    }
    return qss;
}

bool ThemeLoader::applyTheme(const QString& themeId, QString* loadedPathOut, QString* errorOut) {
    const QString targetId = themeId.isEmpty() ? QStringLiteral("prosound_dark") : themeId;
    const QString themeDir = resolveThemeDir(targetId);

    QHash<QString, QString> loadedTokens;
    QString themeErr;
    QString qss = loadThemeFromDir(themeDir, &loadedTokens, &themeErr);
    if (!qss.isEmpty()) {
        activeTokens() = std::move(loadedTokens);
        activeThemeIdStorage() = targetId;
        if (loadedPathOut) {
            *loadedPathOut = QDir(themeDir).filePath(QStringLiteral("theme.qss"));
        }
        if (qApp) {
            qApp->setStyleSheet(qss);
        }
        return true;
    }

    // Fallback seguro para o tema dark legado se o tema pedido estiver ausente/quebrado.
    const QString fallbackPath = resolveThemePath();
    if (loadedPathOut) {
        *loadedPathOut = fallbackPath;
    }
    QString fallbackErr;
    QFile fallbackFile(fallbackPath);
    if (fallbackFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&fallbackFile);
        in.setEncoding(QStringConverter::Utf8);
        QHash<QString, QString> fallbackTokens;
        qss = expandLegacyAtTokens(in.readAll(), &fallbackTokens);
        if (!qss.isEmpty()) {
            activeTokens() = std::move(fallbackTokens);
            activeThemeIdStorage() = QStringLiteral("legacy_fallback");
            if (qApp) {
                qApp->setStyleSheet(qss);
            }
            if (errorOut) {
                *errorOut = themeErr;
            }
            return true;
        }
        fallbackErr = QString("Arquivo QSS de fallback vazio: %1").arg(fallbackPath);
    } else {
        fallbackErr = QString("Não foi possível abrir fallback: %1 (%2)")
                          .arg(fallbackPath, fallbackFile.errorString());
    }

    if (errorOut) {
        *errorOut = themeErr.isEmpty() ? fallbackErr : (themeErr + QStringLiteral(" | ") + fallbackErr);
    }
    return false;
}

bool ThemeLoader::applyDarkTheme(QString* loadedPathOut, QString* errorOut) {
    return applyTheme(QStringLiteral("prosound_dark"), loadedPathOut, errorOut);
}

namespace {

QString resolveSettingsFilePath(const QString& overrideDir) {
    QString base = overrideDir;
    if (base.isEmpty()) {
        base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    }
    if (base.isEmpty()) {
        base = QDir::currentPath();
    }
    return QDir(base).filePath(QStringLiteral("ui_settings.json"));
}

} // namespace

bool ThemeLoader::saveThemePreference(const QString& themeId, const QString& overrideDir) {
    const QString path = resolveSettingsFilePath(overrideDir);
    QDir().mkpath(QFileInfo(path).absolutePath());

    QJsonObject obj;
    {
        QFile existing(path);
        if (existing.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QJsonDocument doc = QJsonDocument::fromJson(existing.readAll());
            if (doc.isObject()) {
                obj = doc.object();
            }
        }
    }
    obj.insert(QStringLiteral("themeId"),
               themeId.isEmpty() ? QStringLiteral("prosound_dark") : themeId);

    QFile out(path);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return false;
    }
    out.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    return true;
}

QString ThemeLoader::loadSavedThemeId(const QString& overrideDir) {
    const QString path = resolveSettingsFilePath(overrideDir);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QStringLiteral("prosound_dark");
    }
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return QStringLiteral("prosound_dark");
    }
    const QString saved = doc.object().value(QStringLiteral("themeId")).toString().trimmed();
    return saved.isEmpty() ? QStringLiteral("prosound_dark") : saved;
}

bool ThemeLoader::applySavedTheme(QString* loadedPathOut,
                                  QString* errorOut,
                                  const QString& overrideDir) {
    const QString savedId = loadSavedThemeId(overrideDir);
    if (savedId != QLatin1String("prosound_dark")) {
        const QList<ThemeInfo> themes = availableThemes();
        bool exists = false;
        for (const ThemeInfo& t : themes) {
            if (t.id == savedId) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            return applyDarkTheme(loadedPathOut, errorOut);
        }
    }
    return applyTheme(savedId, loadedPathOut, errorOut);
}

QString ThemeLoader::token(const QString& name, const QString& fallback) {
    return activeTokens().value(name, fallback);
}

QColor ThemeLoader::color(const QString& tokenName, const QColor& fallback) {
    const QString val = activeTokens().value(tokenName);
    if (val.isEmpty()) {
        return fallback;
    }
    const QColor parsed(val);
    return parsed.isValid() ? parsed : fallback;
}

QString ThemeLoader::currentThemeId() {
    return activeThemeIdStorage();
}

} // namespace prosound::ui
