// P2.3 - E2E REAL: instancia o MainWindow de verdade, carrega um .STY Korg pelo
// caminho real (loadKorgStyleFile), clica nos botoes do RhythmStrip (mouse de
// verdade) e verifica o estado real do app: motor (activeKorgElement/korgPlaying),
// simulationLog() real, BPM do display e o NOME DO RITMO no LCD.
//
// Relatorio: imprime [PASS]/[FAIL], grava P2_3E2ETests.result.txt ao lado do exe
// e, se executado por duplo clique (console interativo), aguarda ENTER no fim.
#include "audio/AudioEngine.hpp"
#include "core/ArrangerCore.hpp"
#include "ui/MainWindow.hpp"
#include "ui/widgets/RhythmStrip.hpp"

#include <cstdio>
#include <cstdlib>
#include <iostream>

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QString>
#include <QStringList>
#include <QTest>
#include <QTextStream>
#include <QWidget>

#ifdef _WIN32
#include <io.h>
#endif

using namespace prosound;

namespace {

int g_failures = 0;
QStringList g_report;

void check(bool cond, const QString& msg) {
    const QString line = (cond ? QStringLiteral("[PASS] ") : QStringLiteral("[FAIL] ")) + msg;
    g_report << line;
    if (cond) {
        std::cout << line.toStdString() << "\n";
    } else {
        std::cerr << line.toStdString() << "\n";
        ++g_failures;
    }
}

bool ledOn(QPushButton* b) {
    if (!b) return false;
    if (auto* led = b->findChild<QFrame*>(QStringLiteral("hwLed"))) {
        return led->property("ledOn").toBool();
    }
    return false;
}

bool logHas(const QStringList& log, const QString& a, const QString& b = QString()) {
    for (const QString& l : log) {
        if (l.contains(a) && (b.isEmpty() || l.contains(b))) return true;
    }
    return false;
}

bool logHasSimEvents(const QStringList& log) {
    return logHas(log, QStringLiteral("SIM ch="));
}

// Espera (processando eventos) ate pred() == true ou estourar o tempo.
template <typename Pred>
bool waitFor(Pred pred, int ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (pred()) return true;
        QTest::qWait(20);
    }
    return pred();
}

bool isInteractiveConsole() {
#ifdef _WIN32
    return _isatty(_fileno(stdin)) != 0;
#else
    return false;
#endif
}

void writeResultFile() {
    const QString path =
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("P2_3E2ETests.result.txt"));
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) return;
    QTextStream out(&f);
    out << (g_failures == 0 ? "RESULT: PASS\n" : "RESULT: FAIL\n");
    out << "failures=" << g_failures << "\n\n";
    for (const QString& l : g_report) out << l << "\n";
}

} // namespace

int main(int argc, char** argv) {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;
    QApplication app(argc, argv);

    const QString kFav1 =
        QStringLiteral("C:/Users/Robson/source/Prosound-wk/sf2/OriginalJan2025.SET/STYLE/FAVORITE01.STY");
    if (!QFile::exists(kFav1)) {
        g_report << QStringLiteral("SKIP: fixture FAVORITE01.STY ausente");
        std::cout << g_report.last().toStdString() << "\n";
        writeResultFile();
        return 0;
    }

    core::ArrangerCore core;
    audio::AudioEngine audio(core);
    ui::MainWindow win(core, audio);
    win.show();
    win.setOperationMode(midi::OperationMode::Laboratory); // libera a simulacao
    win.setSimulateNoKorg(true);
    check(win.simulateNoKorg(), QStringLiteral("modo simulacao ligado em Laboratory"));

    // Carrega o estilo real (mesmo caminho do browser).
    const bool loaded = win.loadKorgStyleFile(kFav1, 0);
    check(loaded, QStringLiteral("loadKorgStyleFile(FAVORITE01)"));
    if (!loaded) {
        win.hide();
        writeResultFile();
        return 1;
    }

    auto* strip = [&]() -> ui::RhythmStrip* {
        for (QWidget* w : QApplication::allWidgets()) {
            if (auto* s = qobject_cast<ui::RhythmStrip*>(w)) return s;
        }
        return nullptr;
    }();
    check(strip != nullptr, QStringLiteral("RhythmStrip encontrado na arvore real"));
    if (!strip) {
        win.hide();
        writeResultFile();
        return 1;
    }

    QSpinBox* spin = nullptr;
    for (QWidget* w : QApplication::allWidgets()) {
        if (w->objectName() == QStringLiteral("lcdBpmSpin")) {
            spin = qobject_cast<QSpinBox*>(w);
            break;
        }
    }
    check(spin != nullptr, QStringLiteral("spinbox de BPM encontrado"));
    check(spin && spin->value() == 0, QStringLiteral("BPM 0 do arquivo continua no display"));

    QLabel* styleNameLabel = nullptr;
    for (QWidget* w : QApplication::allWidgets()) {
        if (w->objectName() == QStringLiteral("lcdStyleName")) {
            styleNameLabel = qobject_cast<QLabel*>(w);
            break;
        }
    }
    check(styleNameLabel != nullptr, QStringLiteral("label do nome do ritmo encontrado"));
    const QString initialName = styleNameLabel ? styleNameLabel->text() : QString();
    check(!initialName.isEmpty() && initialName != QStringLiteral("Nenhum ritmo selecionado"),
          QStringLiteral("nome do ritmo no LCD apos carga: \"%1\"").arg(initialName));

    // Acelera o relogio interno (spinbox do cabecalho -> player.setBpm).
    if (spin) spin->setValue(300);
    QTest::qWait(30);

    // (1) PARADO + AUTO FILL OFF: MAIN D aplica na hora, so ele aceso.
    strip->autoFillButton()->setChecked(false);
    win.clearSimulationLog();
    QTest::mouseClick(strip->mainButton(3), Qt::LeftButton); // MAIN D
    QTest::qWait(30);
    check(win.activeKorgElement() == 3, QStringLiteral("parado: MAIN D aplica na hora (Var4)"));
    check(strip->mainButton(3)->isChecked(), QStringLiteral("parado: MAIN D aceso"));
    check(!strip->mainButton(0)->isChecked(), QStringLiteral("parado: MAIN A apagado"));
    check(logHas(win.simulationLog(), QStringLiteral("MAIN D"), QStringLiteral("imediato")),
          QStringLiteral("parado: log mostra troca imediata"));
    check(styleNameLabel && styleNameLabel->text() == initialName,
          QStringLiteral("nome do ritmo no LCD preservado apos clique em MAIN"));

    // (2) TOCANDO + AUTO FILL OFF: agenda e entra na virada (motor aplica).
    QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // START
    check(waitFor([&] { return win.korgPlaying(); }, 1500),
          QStringLiteral("START em simulacao liga o player"));
    win.clearSimulationLog();
    QTest::mouseClick(strip->mainButton(1), Qt::LeftButton); // MAIN B
    check(logHas(win.simulationLog(), QStringLiteral("MAIN B"), QStringLiteral("aguarda virada")),
          QStringLiteral("tocando: log mostra aguarda virada"));
    check(waitFor([&] { return win.activeKorgElement() == 1; }, 6000),
          QStringLiteral("tocando: MAIN B entra na virada (Var2)"));
    check(styleNameLabel && styleNameLabel->text() == initialName,
          QStringLiteral("nome do ritmo no LCD preservado apos clique em MAIN tocando"));
    QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // STOP
    QTest::qWait(60);
    check(logHasSimEvents(win.simulationLog()), QStringLiteral("relogio andou em simulacao"));

    // (3) TOCANDO + AUTO FILL ON: MAIN C -> FILL3 na virada -> entra MAIN C.
    strip->autoFillButton()->setChecked(true);
    win.clearSimulationLog();
    QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // START
    (void)waitFor([&] { return win.korgPlaying(); }, 1500);
    win.clearSimulationLog();
    QTest::mouseClick(strip->mainButton(2), Qt::LeftButton); // MAIN C
    check(logHas(win.simulationLog(), QStringLiteral("MAIN C"), QStringLiteral("aguarda virada")),
          QStringLiteral("tocando+ON: log mostra aguarda virada"));
    bool sawFill = false;
    const bool reachedMainC = waitFor(
        [&] {
            const int e = win.activeKorgElement();
            if (e == 13) sawFill = true; // FILL3 (one-shot)
            return e == 2;                // MAIN C
        },
        8000);
    check(reachedMainC, QStringLiteral("tocando+ON: entra em MAIN C (Var3)"));
    check(sawFill, QStringLiteral("tocando+ON: FILL3 tocou antes de MAIN C"));
    check(styleNameLabel && styleNameLabel->text() == initialName,
          QStringLiteral("nome do ritmo no LCD preservado apos clique em FILL"));
    QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // STOP
    QTest::qWait(60);
    check(logHasSimEvents(win.simulationLog()), QStringLiteral("relogio andou com AUTO FILL"));
    check(!strip->mainButton(1)->isChecked() || win.activeKorgElement() == 2,
          QStringLiteral("apenas a secao ativa fica acesa"));

    // (4) PARADO + AUTO FILL ON: troca imediata (MAIN A), sem FILL.
    check(!win.korgPlaying(), QStringLiteral("player parado apos STOP"));
    win.clearSimulationLog();
    QTest::mouseClick(strip->mainButton(0), Qt::LeftButton); // MAIN A
    QTest::qWait(30);
    check(win.activeKorgElement() == 0, QStringLiteral("parado: MAIN A aplica na hora"));
    check(logHas(win.simulationLog(), QStringLiteral("imediato")),
          QStringLiteral("parado: log imediato"));

    // (5) LIVE sem Korg (bug reportado): START e bloqueado e FILL nao trava.
    win.setOperationMode(midi::OperationMode::LiveShow);
    win.setSimulateNoKorg(true); // em LiveShow a simulacao e forcada OFF
    check(!win.simulateNoKorg(), QStringLiteral("LiveShow trava a simulacao"));
    QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // START (sem Korg)
    QTest::qWait(60);
    check(!win.korgPlaying(), QStringLiteral("LiveShow sem Korg: START nao inicia"));
    check(!strip->startStopButton()->isChecked(),
          QStringLiteral("LiveShow sem Korg: botao START/STOP volta a apagado"));
    win.clearSimulationLog();
    QTest::mouseClick(strip->fillButton(0), Qt::LeftButton); // FILL 1 parado
    QTest::qWait(80);
    check(win.activeKorgElement() == 0,
          QStringLiteral("parado: FILL nao rouba o ativo (continua MAIN A)"));
    check(!ledOn(strip->fillButton(0)), QStringLiteral("parado: FILL nao fica aceso"));
    check(strip->mainButton(0)->isChecked(), QStringLiteral("parado: MAIN A continua aceso"));
    check(styleNameLabel && styleNameLabel->text() == initialName,
          QStringLiteral("nome do ritmo no LCD preservado no LIVE"));

    win.hide();
    writeResultFile();

    const QString summary =
        g_failures == 0
            ? QStringLiteral("P2_3E2ETests: TODOS OS TESTES PASSARAM")
            : QStringLiteral("P2_3E2ETests: %1 FALHA(S) - veja o log acima").arg(g_failures);
    if (g_failures == 0) {
        std::cout << summary.toStdString() << "\n";
    } else {
        std::cerr << summary.toStdString() << "\n";
    }

    // Duplo clique no Explorer: console interativo -> nao fecha sem ler o resultado.
    if (isInteractiveConsole()) {
        std::cout << "Resultado tambem em P2_3E2ETests.result.txt. Pressione ENTER para fechar...";
        std::cout.flush();
        std::cin.get();
    }
    return g_failures == 0 ? 0 : 1;
}
