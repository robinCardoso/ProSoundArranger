#include "ui/ThemeLoader.hpp"
#include "ui/lcd/MenuView.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QTemporaryDir>
#include <QVBoxLayout>
#include <QtTest/QtTest>
#include <iostream>
#include <map>

using prosound::ui::ThemeLoader;

namespace {

void check(bool cond, const QString& msg) {
    if (!cond) {
        std::cerr << "FAIL: " << msg.toStdString() << "\n";
        std::exit(1);
    }
}

QColor centerPixel(QWidget* w) {
    const QImage im = w->grab().toImage();
    return im.pixelColor(im.width() / 2, im.height() / 2);
}

QColor dominantColor(QWidget* w) {
    const QImage im = w->grab().toImage();
    std::map<QRgb, int> hist;
    for (int y = 0; y < im.height(); ++y) {
        for (int x = 0; x < im.width(); ++x) {
            ++hist[im.pixel(x, y)];
        }
    }
    QRgb best = 0;
    int bestCount = -1;
    for (const auto& [rgb, cnt] : hist) {
        if (cnt > bestCount) {
            bestCount = cnt;
            best = rgb;
        }
    }
    return QColor::fromRgb(best);
}

void testLoadProsoundDarkAndParity() {
    QString loadedPath;
    QString err;
    const bool ok = ThemeLoader::applyDarkTheme(&loadedPath, &err);
    check(ok, QStringLiteral("applyDarkTheme deve retornar true: %1").arg(err));
    check(ThemeLoader::currentThemeId() == QStringLiteral("prosound_dark"),
          QStringLiteral("currentThemeId esperado 'prosound_dark', obtido '%1'")
              .arg(ThemeLoader::currentThemeId()));
    check(loadedPath.endsWith(QStringLiteral("theme.qss")),
          QStringLiteral("loadedPath deve apontar para theme.qss: %1").arg(loadedPath));

    check(ThemeLoader::color(QStringLiteral("cor.botao.primario")) == QColor(QStringLiteral("#1976d2")),
          "token cor.botao.primario deve ser #1976d2");
    check(ThemeLoader::color(QStringLiteral("cor.fundo.janela")) == QColor(QStringLiteral("#16181d")),
          "token cor.fundo.janela deve ser #16181d");
    check(ThemeLoader::color(QStringLiteral("cor.texto.primario")) == QColor(QStringLiteral("#e6e8ec")),
          "token cor.texto.primario deve ser #e6e8ec");

    // DS.2: theme.qss expandido nao tem tokens pendentes e contem as regras globais base.
    const QString themeQss = ThemeLoader::loadThemeFromDir(ThemeLoader::resolveThemeDir());
    check(!themeQss.isEmpty(), "theme.qss nao pode ser vazio");
    check(!themeQss.contains(QStringLiteral("{{")), "theme.qss nao deve conter tokens nao resolvidos");
    check(themeQss.contains(QStringLiteral("QPushButton:disabled")), "regras base: QPushButton:disabled");
    check(themeQss.contains(QStringLiteral("QPushButton[variant=\"primario\"]")), "regras base: variant=primario");
    check(themeQss.contains(QStringLiteral("QRadioButton::indicator:checked")), "regras base: QRadioButton");
    check(themeQss.contains(QStringLiteral("QCheckBox::indicator:checked")), "regras base: QCheckBox");
    check(themeQss.contains(QStringLiteral("QScrollBar:vertical")), "regras base: QScrollBar");
}

void testFallbackOnMissingOrBrokenTheme() {
    QString err;
    const bool okMissing = ThemeLoader::applyTheme(QStringLiteral("tema_que_nao_existe"), nullptr, &err);
    check(okMissing, "tema inexistente deve fazer fallback seguro sem crash");
    check(ThemeLoader::currentThemeId() == QStringLiteral("legacy_fallback"),
          "fallback deve registrar legacy_fallback");
    check(!qApp->styleSheet().isEmpty(), "stylesheet nao pode ficar vazio apos fallback");

    // Pasta com theme.json corrompido
    QTemporaryDir brokenDir;
    QFile badJson(brokenDir.filePath(QStringLiteral("theme.json")));
    check(badJson.open(QIODevice::WriteOnly), "criar theme.json corrompido");
    badJson.write("{ invalido json");
    badJson.close();

    QHash<QString, QString> tokens;
    QString parseErr;
    const QString brokenQss = ThemeLoader::loadThemeFromDir(brokenDir.path(), &tokens, &parseErr);
    check(brokenQss.isEmpty() && !parseErr.isEmpty(),
          "theme.json corrompido deve falhar graciosamente com mensagem de erro");

    // Restaura prosound_dark
    check(ThemeLoader::applyDarkTheme(), "restaurar prosound_dark");
}

void testLiveTokenReloadChangesPixelWithoutRecompile() {
    QTemporaryDir tmpTheme;
    const QString darkDir = ThemeLoader::resolveThemeDir(QStringLiteral("prosound_dark"));
    QFile srcJson(QDir(darkDir).filePath(QStringLiteral("theme.json")));
    check(srcJson.open(QIODevice::ReadOnly), "ler prosound_dark/theme.json");
    QByteArray jsonBytes = srcJson.readAll();
    srcJson.close();

    QFile srcQss(QDir(darkDir).filePath(QStringLiteral("theme.qss")));
    check(srcQss.open(QIODevice::ReadOnly), "ler prosound_dark/theme.qss");
    const QByteArray qssBytes = srcQss.readAll();
    srcQss.close();

    // Cria tema temporario com cor.botao.primario azul original (#1976d2)
    {
        QFile dstJson(tmpTheme.filePath(QStringLiteral("theme.json")));
        check(dstJson.open(QIODevice::WriteOnly), "escrever temp theme.json");
        dstJson.write(jsonBytes);
        QFile dstQss(tmpTheme.filePath(QStringLiteral("theme.qss")));
        check(dstQss.open(QIODevice::WriteOnly), "escrever temp theme.qss");
        dstQss.write(qssBytes);
    }

    QPushButton btn(QStringLiteral("Botão Teste"));
    btn.setCheckable(true);
    btn.setChecked(true);
    btn.resize(140, 44);
    btn.show();
    QTest::qWait(80);

    const QString qssBlue = ThemeLoader::loadThemeFromDir(tmpTheme.path());
    qApp->setStyleSheet(qssBlue);
    QTest::qWait(80);
    const QColor cBlue = centerPixel(&btn);
    check(cBlue.blue() > cBlue.red() + 60,
          QStringLiteral("antes da troca: botao checked deve ser azul (rgb %1,%2,%3)")
              .arg(cBlue.red()).arg(cBlue.green()).arg(cBlue.blue()));

    // Altera apenas o token no JSON (simulando edicao + F5 sem recompilar)
    jsonBytes.replace("\"#1976d2\"", "\"#2e7d32\"");
    {
        QFile dstJson(tmpTheme.filePath(QStringLiteral("theme.json")));
        check(dstJson.open(QIODevice::WriteOnly | QIODevice::Truncate), "atualizar temp theme.json");
        dstJson.write(jsonBytes);
    }
    const QString qssGreen = ThemeLoader::loadThemeFromDir(tmpTheme.path());
    qApp->setStyleSheet(qssGreen);
    QTest::qWait(80);
    const QColor cGreen = centerPixel(&btn);
    check(cGreen.green() > cGreen.blue() + 30 && cGreen.green() > cGreen.red() + 30,
          QStringLiteral("apos troca de token + reload: botao checked deve ser verde (rgb %1,%2,%3)")
              .arg(cGreen.red()).arg(cGreen.green()).arg(cGreen.blue()));

    // Restaura prosound_dark
    check(ThemeLoader::applyDarkTheme(), "restaurar prosound_dark apos teste live");
}

void testGlobalBaseControlsPixelProof() {
    check(ThemeLoader::applyDarkTheme(), "aplicar prosound_dark para prova por pixel");

    // 1. QPushButton variant=primario habilitado vs desabilitado
    QPushButton primaryBtn(QStringLiteral("Primario"));
    primaryBtn.setProperty("variant", QStringLiteral("primario"));
    primaryBtn.resize(140, 40);
    primaryBtn.show();
    QTest::qWait(60);
    const QColor cEnabled = dominantColor(&primaryBtn);
    check(cEnabled.blue() > cEnabled.red() + 60,
          QStringLiteral("variant=primario habilitado deve ser azul (rgb %1,%2,%3)")
              .arg(cEnabled.red()).arg(cEnabled.green()).arg(cEnabled.blue()));

    primaryBtn.setEnabled(false);
    QTest::qWait(60);
    const QColor cDisabled = dominantColor(&primaryBtn);
    check(cDisabled.blue() <= cDisabled.red() + 20 && cDisabled.red() < 60,
          QStringLiteral("variant=primario desabilitado deve ser cinza escuro (rgb %1,%2,%3)")
              .arg(cDisabled.red()).arg(cDisabled.green()).arg(cDisabled.blue()));

    // 2. QRadioButton marcado vs desmarcado (indicador azul #4fc3f7 quando marcado)
    QRadioButton rb(QStringLiteral("Radio"));
    rb.resize(120, 30);
    rb.show();
    QTest::qWait(60);
    auto countCyanPixels = [](QWidget* w, int maxW) {
        const QImage im = w->grab().toImage();
        int n = 0;
        for (int y = 0; y < im.height(); ++y) {
            for (int x = 0; x < std::min(maxW, im.width()); ++x) {
                const QColor c = im.pixelColor(x, y);
                if (c.blue() > 200 && c.green() > 150 && c.red() < 120) ++n;
            }
        }
        return n;
    };
    const int rbOff = countCyanPixels(&rb, 24);
    rb.setChecked(true);
    QTest::qWait(60);
    const int rbOn = countCyanPixels(&rb, 24);
    check(rbOn > rbOff + 10,
          QStringLiteral("QRadioButton marcado deve exibir indicador ciano (%1 vs %2 px)").arg(rbOn).arg(rbOff));

    // 3. QCheckBox marcado vs desmarcado (check branco visivel)
    QCheckBox cb(QStringLiteral("Check"));
    cb.resize(120, 30);
    cb.show();
    QTest::qWait(60);
    auto countWhitePixels = [](QWidget* w, int maxW) {
        const QImage im = w->grab().toImage();
        int n = 0;
        for (int y = 0; y < im.height(); ++y) {
            for (int x = 0; x < std::min(maxW, im.width()); ++x) {
                const QColor c = im.pixelColor(x, y);
                if (c.red() > 225 && c.green() > 225 && c.blue() > 225) ++n;
            }
        }
        return n;
    };
    const int cbOff = countWhitePixels(&cb, 24);
    cb.setChecked(true);
    QTest::qWait(60);
    const int cbOn = countWhitePixels(&cb, 24);
    check(cbOn > cbOff + 3,
          QStringLiteral("QCheckBox marcado deve exibir check branco (%1 vs %2 px)").arg(cbOn).arg(cbOff));

    // 4. QListWidget item selecionado (#1e3a5f azul escuro)
    QListWidget list;
    list.addItem(QStringLiteral("Item 1"));
    list.addItem(QStringLiteral("Item 2"));
    list.resize(160, 80);
    list.show();
    list.setCurrentRow(0);
    QTest::qWait(60);
    const QImage listIm = list.viewport()->grab().toImage();
    const QRect itemRect = list.visualItemRect(list.item(0));
    const QColor selC = listIm.pixelColor(itemRect.right() - 10, itemRect.center().y());
    check(selC.blue() > selC.red() + 30,
          QStringLiteral("QListWidget::item:selected deve ter fundo azulado (rgb %1,%2,%3)")
              .arg(selC.red()).arg(selC.green()).arg(selC.blue()));
}

void testDs3PalcoAltoContrasteSwitchInMenu() {
    check(ThemeLoader::applyDarkTheme(), "DS.3: iniciar em prosound_dark");

    const QList<prosound::ui::ThemeInfo> themes = ThemeLoader::availableThemes();
    bool hasDark = false;
    bool hasPalco = false;
    for (const auto& t : themes) {
        if (t.id == QLatin1String("prosound_dark")) hasDark = true;
        if (t.id == QLatin1String("palco_alto_contraste")) hasPalco = true;
    }
    check(hasDark && hasPalco, "DS.3: availableThemes deve listar prosound_dark e palco_alto_contraste");

    prosound::ui::MenuView menu;
    auto* combo = menu.findChild<QComboBox*>(QStringLiteral("menuThemeCombo"));
    check(combo != nullptr, "DS.3: MenuView deve conter menuThemeCombo");
    const int palcoIdx = combo->findData(QStringLiteral("palco_alto_contraste"));
    check(palcoIdx >= 0, "DS.3: menuThemeCombo deve conter palco_alto_contraste");

    // Dialog de prova com fundo, label, botao primario e botao desabilitado
    QDialog dlg;
    dlg.setWindowTitle(QStringLiteral("Prova DS.3"));
    dlg.resize(360, 180);
    auto* lay = new QVBoxLayout(&dlg);
    auto* lbl = new QLabel(QStringLiteral("Texto de Palco"), &dlg);
    auto* primBtn = new QPushButton(QStringLiteral("Enviar"), &dlg);
    primBtn->setProperty("variant", QStringLiteral("primario"));
    auto* disBtn = new QPushButton(QStringLiteral("Desabilitado"), &dlg);
    disBtn->setProperty("variant", QStringLiteral("primario"));
    disBtn->setEnabled(false);
    lay->addWidget(lbl);
    lay->addWidget(primBtn);
    lay->addWidget(disBtn);
    dlg.show();
    QTest::qWait(80);

    const QColor darkBg = dominantColor(&dlg);
    const QColor darkPrim = dominantColor(primBtn);
    check(darkBg == QColor(0x1c, 0x20, 0x26),
          QStringLiteral("DS.3 dark: fundo dialog esperado #1c2026, obtido rgb(%1,%2,%3)")
              .arg(darkBg.red()).arg(darkBg.green()).arg(darkBg.blue()));
    check(darkPrim == QColor(0x19, 0x76, 0xd2),
          QStringLiteral("DS.3 dark: primario esperado #1976d2, obtido rgb(%1,%2,%3)")
              .arg(darkPrim.red()).arg(darkPrim.green()).arg(darkPrim.blue()));

    const QString outDir = QDir::current().filePath(QStringLiteral("ds3_proof"));
    QDir().mkpath(outDir);
    dlg.grab().save(outDir + QStringLiteral("/ds3_dark_dialog.png"));

    // Troca no combo do MenuView em runtime (sem recompilar)
    combo->setCurrentIndex(palcoIdx);
    QTest::qWait(100);
    check(ThemeLoader::currentThemeId() == QStringLiteral("palco_alto_contraste"),
          "DS.3: currentThemeId deve mudar para palco_alto_contraste");

    const QColor palcoBg = dominantColor(&dlg);
    const QColor palcoPrim = dominantColor(primBtn);
    const QColor palcoDis = dominantColor(disBtn);
    check(palcoBg == QColor(0x00, 0x00, 0x00),
          QStringLiteral("DS.3 palco: fundo dialog esperado #000000, obtido rgb(%1,%2,%3)")
              .arg(palcoBg.red()).arg(palcoBg.green()).arg(palcoBg.blue()));
    check(palcoPrim == QColor(0x00, 0x66, 0xff),
          QStringLiteral("DS.3 palco: primario esperado #0066ff, obtido rgb(%1,%2,%3)")
              .arg(palcoPrim.red()).arg(palcoPrim.green()).arg(palcoPrim.blue()));
    check(palcoDis == QColor(0x0d, 0x0d, 0x0d),
          QStringLiteral("DS.3 palco: desabilitado esperado #0d0d0d, obtido rgb(%1,%2,%3)")
              .arg(palcoDis.red()).arg(palcoDis.green()).arg(palcoDis.blue()));
    dlg.grab().save(outDir + QStringLiteral("/ds3_palco_dialog.png"));

    // Restaura prosound_dark
    const int darkIdx = combo->findData(QStringLiteral("prosound_dark"));
    check(darkIdx >= 0, "DS.3: menuThemeCombo deve conter prosound_dark");
    combo->setCurrentIndex(darkIdx);
    QTest::qWait(60);
    check(ThemeLoader::currentThemeId() == QStringLiteral("prosound_dark"),
          "DS.3: volta para prosound_dark");
}

void testDs4ThemePersistenceAndFallback() {
    QTemporaryDir cfgDir;

    // 1. Sem arquivo salvo -> padrao prosound_dark
    check(ThemeLoader::loadSavedThemeId(cfgDir.path()) == QStringLiteral("prosound_dark"),
          "DS.4: sem arquivo salvo deve retornar prosound_dark");

    // 2. Salva palco_alto_contraste e recarrega via applySavedTheme
    check(ThemeLoader::saveThemePreference(QStringLiteral("palco_alto_contraste"), cfgDir.path()),
          "DS.4: saveThemePreference deve retornar true");
    check(ThemeLoader::loadSavedThemeId(cfgDir.path()) == QStringLiteral("palco_alto_contraste"),
          "DS.4: loadSavedThemeId deve retornar palco_alto_contraste");
    check(ThemeLoader::applySavedTheme(nullptr, nullptr, cfgDir.path()),
          "DS.4: applySavedTheme deve aplicar palco_alto_contraste");
    check(ThemeLoader::currentThemeId() == QStringLiteral("palco_alto_contraste"),
          "DS.4: currentThemeId deve ser palco_alto_contraste apos applySavedTheme");
    check(ThemeLoader::color(QStringLiteral("cor.fundo.dialog")) == QColor(0x00, 0x00, 0x00),
          "DS.4: token cor.fundo.dialog deve ser #000000 apos recarregar tema salvo");

    // 3. ID inexistente salvo -> fallback seguro para prosound_dark
    check(ThemeLoader::saveThemePreference(QStringLiteral("tema_removido"), cfgDir.path()),
          "DS.4: salvar tema inexistente");
    check(ThemeLoader::applySavedTheme(nullptr, nullptr, cfgDir.path()),
          "DS.4: applySavedTheme com ID inexistente nao pode falhar");
    check(ThemeLoader::currentThemeId() == QStringLiteral("prosound_dark"),
          "DS.4: fallback para prosound_dark quando tema salvo nao existe");

    // 4. Arquivo ui_settings.json corrompido -> fallback seguro para prosound_dark
    {
        QFile bad(QDir(cfgDir.path()).filePath(QStringLiteral("ui_settings.json")));
        check(bad.open(QIODevice::WriteOnly | QIODevice::Truncate), "DS.4: abrir ui_settings.json corrompido");
        bad.write("{ json invalido");
    }
    check(ThemeLoader::loadSavedThemeId(cfgDir.path()) == QStringLiteral("prosound_dark"),
          "DS.4: arquivo corrompido deve retornar prosound_dark");
    check(ThemeLoader::applySavedTheme(nullptr, nullptr, cfgDir.path()),
          "DS.4: applySavedTheme com arquivo corrompido deve fazer fallback");
    check(ThemeLoader::currentThemeId() == QStringLiteral("prosound_dark"),
          "DS.4: currentThemeId deve ser prosound_dark apos fallback");
}

} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    testLoadProsoundDarkAndParity();
    testFallbackOnMissingOrBrokenTheme();
    testLiveTokenReloadChangesPixelWithoutRecompile();
    testGlobalBaseControlsPixelProof();
    testDs3PalcoAltoContrasteSwitchInMenu();
    testDs4ThemePersistenceAndFallback();
    std::cout << "ThemeLoaderTests: ALL PASSED\n";
    return 0;
}
