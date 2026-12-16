#include "ui/ThemeLoader.hpp"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QTextStream>
#include <algorithm>
#include <utility>
#include <vector>

namespace prosound::ui {

QString ThemeLoader::resolveThemePath() {
    const QString rel = QStringLiteral("assets/styles/prosound_dark.qss");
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

    std::vector<std::pair<QString, QString>> tokens;
    QStringList bodyLines;
    static const QRegularExpression tokenDeclRe(R"(^\s*(@[A-Za-z0-9_-]+)\s*=\s*(.+?)\s*;\s*$)");

    while (!in.atEnd()) {
        const QString line = in.readLine();
        const QRegularExpressionMatch m = tokenDeclRe.match(line);
        if (m.hasMatch()) {
            tokens.emplace_back(m.captured(1), m.captured(2));
        } else {
            bodyLines.append(line);
        }
    }

    // Replace longer token names first so prefixes do not collide.
    std::sort(tokens.begin(), tokens.end(), [](const auto& a, const auto& b) {
        return a.first.size() > b.first.size();
    });

    QString qss = bodyLines.join('\n');
    for (const auto& [name, value] : tokens) {
        qss.replace(name, value);
    }
    return qss;
}

bool ThemeLoader::applyDarkTheme(QString* loadedPathOut, QString* errorOut) {
    const QString path = resolveThemePath();
    if (loadedPathOut) {
        *loadedPathOut = path;
    }
    QString err;
    const QString qss = loadAndExpandQss(path, &err);
    if (qss.isEmpty()) {
        if (errorOut) {
            *errorOut = err.isEmpty() ? QString("Arquivo QSS vazio: %1").arg(path) : err;
        }
        return false;
    }
    if (qApp) {
        qApp->setStyleSheet(qss);
    }
    return true;
}

} // namespace prosound::ui
