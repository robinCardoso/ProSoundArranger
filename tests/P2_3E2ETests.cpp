// P2.3 - E2E REAL: instancia o MainWindow de verdade, carrega um .STY Korg pelo
// caminho real (loadKorgStyleFile), clica nos botoes do RhythmStrip e verifica o
// estado do app: simulationLog() real, BPM do display e secoes acesas.
#include "audio/AudioEngine.hpp"
#include "core/ArrangerCore.hpp"
#include "ui/MainWindow.hpp"
#include "ui/widgets/RhythmStrip.hpp"

#include <cassert>
#include <iostream>

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QPushButton>
#include <QSpinBox>
#include <QString>
#include <QStringList>
#include <QTest>
#include <QWidget>

using namespace prosound;

// CHECK valido mesmo em Release (-DNDEBUG desliga assert).
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::cerr << "FAIL: " #cond " @ line " << __LINE__ << "\n";          \
            std::cout.flush();                                                   \
            std::cerr.flush();                                                   \
            std::abort();                                                        \
        }                                                                        \
    } while (0)

namespace {
bool logHas(const QStringList& log, const QString& a, const QString& b) {
    for (const QString& l : log) {
        if (l.contains(a) && l.contains(b)) return true;
    }
    return false;
}
bool logHas(const QStringList& log, const QString& token) {
    for (const QString& l : log) {
        if (l.contains(token)) return true;
    }
    return false;
}
bool logHasSimEvents(const QStringList& log) {
    for (const QString& l : log) {
        if (l.contains(QStringLiteral("SIM ch="))) return true;
    }
    return false;
}
} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);

    const QString kFav1 =
        QStringLiteral("C:/Users/Robson/source/Prosound-wk/sf2/OriginalJan2025.SET/STYLE/FAVORITE01.STY");
    if (!QFile::exists(kFav1)) {
        std::cout << "P2_3E2ETests: SKIP (fixture FAVORITE01.STY ausente)\n";
        return 0;
    }

    core::ArrangerCore core;
    audio::AudioEngine audio(core);
    ui::MainWindow win(core, audio);
    win.show();
    win.setOperationMode(midi::OperationMode::Laboratory); // libera a simulacao
    win.setSimulateNoKorg(true);
    CHECK(win.simulateNoKorg());

    // Carrega o estilo real (mesmo caminho do browser).
    CHECK(win.loadKorgStyleFile(kFav1, 0));

    auto* strip = [&]() -> ui::RhythmStrip* {
        for (QWidget* w : QApplication::allWidgets()) {
            if (auto* s = qobject_cast<ui::RhythmStrip*>(w)) return s;
        }
        return nullptr;
    }();
    CHECK(strip != nullptr);
    QSpinBox* spin = nullptr;
    for (QWidget* w : QApplication::allWidgets()) {
        if (w->objectName() == QStringLiteral("lcdBpmSpin")) {
            spin = qobject_cast<QSpinBox*>(w);
            break;
        }
    }
    CHECK(spin != nullptr);
    CHECK(spin->value() == 0); // BPM 0 do arquivo continua no display

    // Acelera o relogio interno (spinbox do cabecalho -> player.setBpm).
    spin->setValue(300);
    QTest::qWait(30);

    // (1) PARADO + AUTO FILL OFF: MAIN D aplica na hora, so ele aceso.
    strip->autoFillButton()->setChecked(false);
    win.clearSimulationLog();
    QTest::mouseClick(strip->mainButton(3), Qt::LeftButton); // MAIN D
    QTest::qWait(30);
    CHECK(strip->mainButton(3)->isChecked());
    CHECK(!strip->mainButton(0)->isChecked());
    CHECK(logHas(win.simulationLog(), QStringLiteral("MAIN D"), QStringLiteral("imediato")));

    // (2) TOCANDO + AUTO FILL OFF: agenda e entra na virada (motor aplica).
    QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // START
    QTest::qWait(120);
    CHECK(win.korgPlaying());
    win.clearSimulationLog();
    QTest::mouseClick(strip->mainButton(1), Qt::LeftButton); // MAIN B
    CHECK(logHas(win.simulationLog(), QStringLiteral("MAIN B"), QStringLiteral("aguarda virada")));
    {
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < 5000 && win.activeKorgElement() != 1) QTest::qWait(30);
    }
    CHECK(win.activeKorgElement() == 1); // Var2 aplicado na virada
    CHECK(strip->mainButton(1)->isChecked());
    QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // STOP (junta a thread)
    QTest::qWait(50);
    CHECK(logHasSimEvents(win.simulationLog())); // relogio andou em simulacao

    // (3) TOCANDO + AUTO FILL ON: MAIN C -> FILL3 na virada -> entra MAIN C.
    strip->autoFillButton()->setChecked(true);
    win.clearSimulationLog();
    QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // START
    QTest::qWait(80);
    win.clearSimulationLog();
    QTest::mouseClick(strip->mainButton(2), Qt::LeftButton); // MAIN C
    CHECK(logHas(win.simulationLog(), QStringLiteral("MAIN C"), QStringLiteral("aguarda virada")));
    bool sawFill3 = false;
    {
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < 6000 && win.activeKorgElement() != 2) {
            if (win.activeKorgElement() == 13) sawFill3 = true; // FILL3 (one-shot)
            QTest::qWait(20);
        }
    }
    CHECK(win.activeKorgElement() == 2); // terminou no MAIN C
    CHECK(sawFill3 || win.activeKorgElement() == 13);
    QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // STOP
    QTest::qWait(50);
    CHECK(logHasSimEvents(win.simulationLog()));

    // (4) PARADO + AUTO FILL ON: troca imediata (MAIN A), sem FILL.
    CHECK(!win.korgPlaying());
    win.clearSimulationLog();
    QTest::mouseClick(strip->mainButton(0), Qt::LeftButton); // MAIN A
    QTest::qWait(30);
    CHECK(win.activeKorgElement() == 0); // aplicado na hora
    CHECK(logHas(win.simulationLog(), QStringLiteral("imediato")));

    std::cout << "P2_3E2ETests: ALL PASSED\n";
    return 0;
}
