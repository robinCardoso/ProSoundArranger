// P2.3 - E2E REAL: instancia o MainWindow de verdade, carrega um .STY Korg pelo
// caminho real (loadKorgStyleFile), clica nos botoes do RhythmStrip (mouse de
// verdade) e verifica o estado real do app: motor (activeKorgElement/korgPlaying),
// simulationLog() real, BPM do display e o NOME DO RITMO no LCD.
//
// Relatorio: imprime [PASS]/[FAIL], grava P2_3E2ETests.result.txt ao lado do exe
// e, se executado por duplo clique (console interativo), aguarda ENTER no fim.
#include "audio/AudioEngine.hpp"
#include "core/ArrangerCore.hpp"
#include "midi/MidiInputManager.hpp"
#include "ui/MainWindow.hpp"
#include "ui/widgets/MixerPanel.hpp"
#include "ui/widgets/PadsAuxPanel.hpp"
#include "ui/widgets/RegistrationBar.hpp"
#include "ui/widgets/RhythmStrip.hpp"

#include <cstdio>
#include <cstdlib>
#include <iostream>

#include <QApplication>
#include <QDial>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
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

ui::PadsAuxPanel* findPadsPanel() {
    for (QWidget* w : QApplication::allWidgets()) {
        if (auto* p = qobject_cast<ui::PadsAuxPanel*>(w)) return p;
    }
    return nullptr;
}

ui::MixerPanel* findMixerPanel() {
    for (QWidget* w : QApplication::allWidgets()) {
        if (auto* m = qobject_cast<ui::MixerPanel*>(w)) return m;
    }
    return nullptr;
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

    QLabel* clockLabel = nullptr;
    for (QWidget* w : QApplication::allWidgets()) {
        if (w->objectName() == QStringLiteral("lcdClock")) {
            clockLabel = qobject_cast<QLabel*>(w);
            break;
        }
    }
    check(clockLabel != nullptr, QStringLiteral("label do relogio (Bar/Beat/Var) encontrado"));
    const QString initialClock = clockLabel ? clockLabel->text() : QString();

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
    QTest::qWait(900); // > 1 compasso a 300 BPM (BAR = 0.8s): bar/beat tem que andar
    check(clockLabel && !clockLabel->text().contains(QStringLiteral("Bar: 1 | Beat: 1")) &&
              clockLabel->text() != initialClock,
          QStringLiteral("telemetria Korg no LCD: bar/beat andam no loop (%1)")
              .arg(clockLabel ? clockLabel->text() : QString()));
    win.clearSimulationLog();
    QTest::mouseClick(strip->mainButton(1), Qt::LeftButton); // MAIN B
    check(logHas(win.simulationLog(), QStringLiteral("MAIN B"), QStringLiteral("aguarda virada")),
          QStringLiteral("tocando: log mostra aguarda virada"));
    check(waitFor([&] { return win.activeKorgElement() == 1; }, 6000),
          QStringLiteral("tocando: MAIN B entra na virada (Var2)"));
    check(styleNameLabel && styleNameLabel->text() == initialName,
          QStringLiteral("nome do ritmo no LCD preservado apos clique em MAIN tocando"));
    QTest::qWait(120);
    check(clockLabel && clockLabel->text().contains(QStringLiteral("Var: B")),
          QStringLiteral("telemetria Korg no LCD: Var: B (%1)")
              .arg(clockLabel ? clockLabel->text() : QString()));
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
    QTest::qWait(150);
    check(clockLabel && clockLabel->text().contains(QStringLiteral("Var: C")),
          QStringLiteral("telemetria Korg no LCD: Var: C (%1)")
              .arg(clockLabel ? clockLabel->text() : QString()));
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

    // (4b) MAIN A -> INTRO 1 (armado parado) -> START toca INTRO e volta ao MAIN A.
    strip->autoFillButton()->setChecked(false);
    QTest::mouseClick(strip->mainButton(0), Qt::LeftButton); // MAIN A (parado)
    QTest::qWait(30);
    win.clearSimulationLog();
    QTest::mouseClick(strip->introButton(0), Qt::LeftButton); // INTRO 1 (id 4)
    QTest::qWait(40);
    check(win.activeKorgElement() == 4, QStringLiteral("INTRO 1 armado parado (id 4)"));
    check(strip->introButton(0)->isChecked(), QStringLiteral("INTRO 1 aceso (armado)"));
    check(logHas(win.simulationLog(), QStringLiteral("INTRO 1"), QStringLiteral("armado")),
          QStringLiteral("log: INTRO 1 armado"));
    QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // START (toca o INTRO)
    check(waitFor([&] { return win.korgPlaying(); }, 1500),
          QStringLiteral("INTRO: START liga o player"));
    bool sawIntro = false;
    const bool backToMainA = waitFor(
        [&] {
            const int e = win.activeKorgElement();
            if (e == 4) sawIntro = true;
            return e == 0; // MAIN A
        },
        12000);
    check(sawIntro, QStringLiteral("INTRO 1 tocou"));
    check(backToMainA, QStringLiteral("INTRO 1 voltou para MAIN A (Var1)"));
    QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // STOP
    QTest::qWait(60);

    // (4c) SYNC START: armado, a 1a tecla (MIDI IN) inicia o ritmo.
    check(!win.korgPlaying(), QStringLiteral("SYNC START: player parado"));
    QTest::mouseClick(strip->mainButton(0), Qt::LeftButton); // MAIN A
    QTest::qWait(30);
    QTest::mouseClick(strip->syncStartButton(), Qt::LeftButton);
    check(strip->syncStartButton()->isChecked(),
          QStringLiteral("SYNC START armado (botao aceso)"));
    auto* midiIn = win.findChild<midi::MidiInputManager*>();
    check(midiIn != nullptr, QStringLiteral("MidiInputManager encontrado"));
    if (midiIn) {
        emit midiIn->noteOnReceived(0, 60, 100);
        emit midiIn->noteOnReceived(0, 64, 100);
        emit midiIn->noteOnReceived(0, 67, 100); // C maior
        check(waitFor([&] { return win.korgPlaying(); }, 1500),
              QStringLiteral("SYNC START: 1o acorde inicia o player"));
        QTest::qWait(120);
        emit midiIn->noteOffReceived(0, 60);
        emit midiIn->noteOffReceived(0, 64);
        emit midiIn->noteOffReceived(0, 67);
    }
    QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // STOP
    QTest::qWait(60);
    QTest::mouseClick(strip->syncStartButton(), Qt::LeftButton); // desarma
    check(!strip->syncStartButton()->isChecked(), QStringLiteral("SYNC START desarmado"));

    // (4d) FASE 3: FADE OUT para o player (e desmarca START/STOP); TAP TEMPO acha o BPM.
    {
        const int savedBpm = 300;
        QTest::mouseClick(strip->mainButton(0), Qt::LeftButton); // MAIN A
        QTest::qWait(30);
        QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // START
        check(waitFor([&] { return win.korgPlaying(); }, 1500),
              QStringLiteral("FADE: START liga o player"));
        QTest::qWait(150);
        QTest::mouseClick(strip->fadeButton(), Qt::LeftButton); // FADE OUT (600ms)
        check(waitFor([&] { return !win.korgPlaying(); }, 2500),
              QStringLiteral("FADE OUT: player para sozinho ao fim do fade"));
        QTest::qWait(150); // sync 80ms desmarca o START/STOP
        check(!strip->startStopButton()->isChecked(),
              QStringLiteral("FADE OUT: START/STOP volta a apagado"));
        // TAP TEMPO (parado): 2 batidas ~400ms => ~150 BPM
        QTest::mouseClick(strip->tapResetButton(), Qt::LeftButton);
        QTest::qWait(400);
        QTest::mouseClick(strip->tapResetButton(), Qt::LeftButton);
        QTest::qWait(60);
        const int tapBpm = spin ? spin->value() : 0;
        check(tapBpm >= 120 && tapBpm <= 180,
              QStringLiteral("TAP TEMPO: BPM ~150 (obtido %1)").arg(tapBpm));
        if (spin) spin->setValue(savedBpm); // restaura 300 BPM
        QTest::qWait(40);
        // FADE IN (parado) inicia o player
        QTest::mouseClick(strip->fadeButton(), Qt::LeftButton);
        check(waitFor([&] { return win.korgPlaying(); }, 1500),
              QStringLiteral("FADE IN: com player parado inicia tocando"));
        QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // STOP
        QTest::qWait(60);
    }

    // (4e) FASE 4: SYNC STOP (soltar a ultima tecla para) + toggles BASS INV / MAN BASS.
    {
        auto* pads = findPadsPanel();
        auto* syncStopBtn = strip->syncStopButton(); // Fase 6: SYNC STOP na barra inferior
        auto* bassInvBtn = pads ? pads->bassInvButton() : nullptr;
        auto* manBassBtn = pads ? pads->manualBassButton() : nullptr;
        check(syncStopBtn && bassInvBtn && manBassBtn,
              QStringLiteral("toggles SYNC STOP (strip) / BASS INV / MAN BASS (KORG CONTROLS) presentes"));
        if (syncStopBtn) QTest::mouseClick(syncStopBtn, Qt::LeftButton); // liga SYNC STOP
        QTest::mouseClick(strip->mainButton(0), Qt::LeftButton);
        QTest::qWait(30);
        QTest::mouseClick(strip->startStopButton(), Qt::LeftButton);
        check(waitFor([&] { return win.korgPlaying(); }, 1500),
              QStringLiteral("SYNC STOP: START toca"));
        auto* midiIn2 = win.findChild<midi::MidiInputManager*>();
        if (midiIn2) {
            emit midiIn2->noteOnReceived(0, 60, 100);
            QTest::qWait(90);
            check(win.korgPlaying(),
                  QStringLiteral("SYNC STOP: com tecla segurada continua tocando"));
            emit midiIn2->noteOffReceived(0, 60);
            check(waitFor([&] { return !win.korgPlaying(); }, 1500),
                  QStringLiteral("SYNC STOP: soltar a ultima tecla para o player"));
            QTest::qWait(130);
            check(!strip->startStopButton()->isChecked(),
                  QStringLiteral("SYNC STOP: START/STOP desmarca"));
        }
        if (syncStopBtn) QTest::mouseClick(syncStopBtn, Qt::LeftButton); // desliga
        if (bassInvBtn) {
            QTest::mouseClick(bassInvBtn, Qt::LeftButton);
            QTest::qWait(20);
            check(bassInvBtn->isChecked(), QStringLiteral("BASS INV toggle liga"));
            QTest::mouseClick(bassInvBtn, Qt::LeftButton);
        }
        if (manBassBtn) {
            QTest::mouseClick(manBassBtn, Qt::LeftButton);
            QTest::qWait(20);
            check(manBassBtn->isChecked(), QStringLiteral("MAN BASS toggle liga"));
            QTest::mouseClick(manBassBtn, Qt::LeftButton);
        }
    }

    // (4f) FASE 5: STS 1..4 (Control), TEMPO LOCK, MEMORY (salvar/restaurar), STYLE CHG.
    {
        auto* pads = findPadsPanel();
        auto* sts1 = pads ? pads->stsButton(0) : nullptr;
        auto* tempoLock = pads ? pads->tempoLockButton() : nullptr;
        auto* memory = pads ? pads->snapshotButton() : nullptr;
        auto* styleChg = pads ? pads->styleChangeButton() : nullptr;
        check(sts1 && tempoLock && memory && styleChg,
              QStringLiteral("controles STS/TEMPO LOCK/MEMORY/STYLE CHG presentes"));
        win.clearSimulationLog();
        if (sts1) QTest::mouseClick(sts1, Qt::LeftButton);
        check(logHas(win.simulationLog(), QStringLiteral("CTRL PC=64"), QStringLiteral("STS 1")),
              QStringLiteral("STS 1 envia PC 64 no Control channel (log)"));
        win.clearSimulationLog();
        if (auto* sts4 = pads ? pads->stsButton(3) : nullptr) {
            QTest::mouseClick(sts4, Qt::LeftButton);
        }
        check(logHas(win.simulationLog(), QStringLiteral("CTRL PC=67"), QStringLiteral("STS 4")),
              QStringLiteral("STS 4 envia PC 67 no Control channel (log)"));

        // TEMPO LOCK: com lock ON o BPM permanece ao recarregar o estilo (que tem tempo 0).
        if (tempoLock) QTest::mouseClick(tempoLock, Qt::LeftButton);
        QTest::qWait(20);
        (void)win.loadKorgStyleFile(kFav1, 0);
        QTest::qWait(40);
        check(spin && spin->value() == 300,
              QStringLiteral("TEMPO LOCK: BPM mantido (300) ao carregar (%1)")
                  .arg(spin ? spin->value() : -1));
        if (tempoLock) QTest::mouseClick(tempoLock, Qt::LeftButton); // desliga

        // MEMORY: grava BPM/mixer/toggles; mudar BPM e restaurar volta ao valor salvo.
        if (memory) {
            QTest::mouseClick(memory, Qt::LeftButton); // ON = guarda
            QTest::qWait(30);
            if (spin) spin->setValue(200);
            QTest::qWait(30);
            QTest::mouseClick(memory, Qt::LeftButton); // OFF = restaura
            QTest::qWait(60);
            check(spin && spin->value() == 300,
                  QStringLiteral("SNAPSHOT: restaura BPM salvo (%1)").arg(spin ? spin->value() : -1));
        }
    }

    // (4g) FASE 8: Registration Memory (RegistrationBar): MEMORY arma gravacao em slot,
    //      recall restaura e FREEZE mantem BPM/mixer.
    {
        auto* rb = []() -> ui::RegistrationBar* {
            for (QWidget* w : QApplication::allWidgets()) {
                if (auto* r = qobject_cast<ui::RegistrationBar*>(w)) return r;
            }
            return nullptr;
        }();
        check(rb != nullptr, QStringLiteral("RegistrationBar encontrada"));
        if (rb) {
            auto* memBtn = rb->memoryButton();
            auto* slot1 = rb->slotButton(0);
            auto* freezeBtn = rb->freezeButton();
            check(memBtn && slot1 && freezeBtn,
                  QStringLiteral("RegistrationBar: MEMORY / slot 1 / FREEZE acessiveis"));
            if (spin) spin->setValue(300);
            QTest::qWait(30);
            // MEMORY armado -> clicar slot 1 grava e desarma
            QTest::mouseClick(memBtn, Qt::LeftButton);
            QTest::qWait(20);
            check(memBtn->isChecked(), QStringLiteral("REG: MEMORY armado (aceso)"));
            QTest::mouseClick(slot1, Qt::LeftButton);
            QTest::qWait(40);
            check(!memBtn->isChecked(), QStringLiteral("REG: MEMORY desarma apos gravar"));
            // mudar BPM para 200 e clicar slot 1 -> recall volta 300
            if (spin) spin->setValue(200);
            QTest::qWait(30);
            QTest::mouseClick(slot1, Qt::LeftButton);
            QTest::qWait(60);
            check(spin && spin->value() == 300,
                  QStringLiteral("REG: slot 1 restaura BPM 300 (%1)").arg(spin ? spin->value() : -1));
            // FREEZE ON -> recall nao muda o BPM (mantem 250)
            QTest::mouseClick(freezeBtn, Qt::LeftButton);
            QTest::qWait(20);
            if (spin) spin->setValue(250);
            QTest::qWait(30);
            QTest::mouseClick(slot1, Qt::LeftButton);
            QTest::qWait(60);
            check(spin && spin->value() == 250,
                  QStringLiteral("REG: FREEZE mantem BPM 250 no recall (%1)").arg(spin ? spin->value() : -1));
            QTest::mouseClick(freezeBtn, Qt::LeftButton); // desliga freeze
            QTest::qWait(20);
            if (spin) spin->setValue(300);
            QTest::qWait(20);
        }
    }

    // (4h) FASE 9: slot grava ritmo (STY) + vozes; FREEZE ON = recall SO vozes; OFF = som + ritmo.
    {
        auto* rb = []() -> ui::RegistrationBar* {
            for (QWidget* w : QApplication::allWidgets()) {
                if (auto* r = qobject_cast<ui::RegistrationBar*>(w)) return r;
            }
            return nullptr;
        }();
        if (rb) {
            auto* memBtn = rb->memoryButton();
            auto* slot2 = rb->slotButton(1);
            auto* freezeBtn = rb->freezeButton();
            if (spin) spin->setValue(300);
            win.automationSetVoice(0, 121, 0, 1, QStringLiteral("TestA"));
            QTest::qWait(20);
            QTest::mouseClick(memBtn, Qt::LeftButton);
            QTest::qWait(20);
            QTest::mouseClick(slot2, Qt::LeftButton);
            QTest::qWait(40);
            check(!memBtn->isChecked(), QStringLiteral("FASE9: MEMORY gravou slot 2 e desarmou"));
            win.automationSetVoice(0, 121, 0, 2, QStringLiteral("TestB"));
            if (spin) spin->setValue(200);
            QTest::qWait(30);
            QTest::mouseClick(freezeBtn, Qt::LeftButton);
            QTest::qWait(20);
            QTest::mouseClick(slot2, Qt::LeftButton);
            QTest::qWait(60);
            check(win.automationVoiceName(0) == QStringLiteral("TestA"),
                  QStringLiteral("FREEZE ON: recall restaura a voz do slot (%1)")
                      .arg(win.automationVoiceName(0)));
            check(spin && spin->value() == 200,
                  QStringLiteral("FREEZE ON: BPM nao muda (%1)").arg(spin ? spin->value() : -1));
            QTest::mouseClick(freezeBtn, Qt::LeftButton);
            QTest::qWait(20);
            win.automationSetVoice(0, 121, 0, 2, QStringLiteral("TestB"));
            if (spin) spin->setValue(200);
            QTest::qWait(30);
            QTest::mouseClick(slot2, Qt::LeftButton);
            QTest::qWait(80);
            check(win.automationVoiceName(0) == QStringLiteral("TestA"),
                  QStringLiteral("FREEZE OFF: recall restaura a voz (%1)")
                      .arg(win.automationVoiceName(0)));
            check(spin && spin->value() == 300,
                  QStringLiteral("FREEZE OFF: recall restaura BPM 300 (%1)")
                      .arg(spin ? spin->value() : -1));
            const QString regFile =
                QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
                QStringLiteral("/registrations.json");
            QFile rf(regFile);
            bool hasStyle = false;
            if (rf.open(QIODevice::ReadOnly)) {
                hasStyle = QString::fromUtf8(rf.readAll()).contains(QStringLiteral("FAVORITE01"));
            }
            check(hasStyle, QStringLiteral("REG: registrations.json guarda o ritmo (stylePath) do slot"));
        }
    }

    // (4i) KNOBS BALANCE/MASTER (RoundKnob): master 0 silencia CC7 do estilo; balance p/ KBD atenua STYLE.
    {
        auto* pads = findPadsPanel();
        auto* balDial = pads ? pads->balanceDial() : nullptr;
        auto* masDial = pads ? pads->masterDial() : nullptr;
        check(balDial && masDial, QStringLiteral("knobs BALANCE/MASTER (RoundKnob) presentes"));
        if (balDial && masDial) {
            check(pads->valueDial() != nullptr, QStringLiteral("knob VALUE presente"));
            QTest::mouseClick(strip->mainButton(0), Qt::LeftButton);
            QTest::qWait(30);
            QTest::mouseClick(strip->startStopButton(), Qt::LeftButton);
            check(waitFor([&] { return win.korgPlaying(); }, 1500),
                  QStringLiteral("KNOBS: player tocando"));
            win.clearSimulationLog();
            masDial->setValue(0); // MASTER 0 -> CC7 0
            QTest::qWait(60);
            check(logHas(win.simulationLog(), QStringLiteral("d1=7 d2=0")),
                  QStringLiteral("MASTER 0: CC7=0 no log de simulacao"));
            win.clearSimulationLog();
            masDial->setValue(127);
            QTest::qWait(60);
            bool nonZero = false;
            for (const QString& l : win.simulationLog()) {
                const int pos = l.indexOf(QStringLiteral("d1=7 d2="));
                if (pos >= 0) {
                    const int v = l.mid(pos + 8).trimmed().toInt();
                    if (v > 0) { nonZero = true; break; }
                }
            }
            check(nonZero, QStringLiteral("MASTER 127: CC7 volta a > 0"));
            win.clearSimulationLog();
            balDial->setValue(64); // BALANCE p/ KBD -> atenua STYLE a 0
            QTest::qWait(60);
            check(logHas(win.simulationLog(), QStringLiteral("d1=7 d2=0")),
                  QStringLiteral("BALANCE +64 (KBD): STYLE atenuado (CC7=0)"));
            balDial->setValue(0);
            QTest::qWait(40);
            QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // STOP
            QTest::qWait(60);
        }
    }

    // (4j) FASE 11: VALUE contextual (default None; clicar no campo define o alvo;
    //      inclui faders do MIXER; so muda BPM quando BPM e o alvo).
    {
        auto* pads = findPadsPanel();
        check(pads != nullptr, QStringLiteral("PadsAuxPanel presente (VALUE)"));
        if (pads) {
            check(pads->valueTarget() == ui::PadsAuxPanel::ValueTarget::None,
                  QStringLiteral("VALUE: alvo inicial = None (nao mexe em BPM sem clicar)"));
            check(pads->valueDial() && !pads->valueDial()->isEnabled(),
                  QStringLiteral("VALUE: dial desabilitado sem alvo"));
            // clique no BPM do LCD -> VALUE vira BPM
            QTest::mouseClick(spin, Qt::LeftButton);
            QTest::qWait(30);
            check(pads->valueTarget() == ui::PadsAuxPanel::ValueTarget::Bpm,
                  QStringLiteral("VALUE: clique no BPM do LCD seleciona Bpm"));
            check(pads->valueDial() && pads->valueDial()->isEnabled(),
                  QStringLiteral("VALUE: dial habilitado com alvo"));
            pads->valueDial()->setValue(150);
            QTest::qWait(40);
            check(spin && spin->value() == 150,
                  QStringLiteral("VALUE (BPM): girar altera BPM (%1)").arg(spin ? spin->value() : -1));
            // BALANCE/MASTER/OCT sao INDEPENDENTES: clicar/girar nao muda o alvo nem o VALUE.
            QTest::mouseClick(pads->balanceLabel(), Qt::LeftButton);
            QTest::qWait(20);
            check(pads->valueTarget() == ui::PadsAuxPanel::ValueTarget::Bpm,
                  QStringLiteral("BALANCE independente: clique no label nao muda o alvo do VALUE"));
            pads->balanceDial()->setValue(40);
            QTest::qWait(30);
            check(pads->balanceLabel() && pads->balanceLabel()->text().contains(QStringLiteral("KBD +40")),
                  QStringLiteral("BALANCE independente: dial atualiza label (%1)")
                      .arg(pads->balanceLabel() ? pads->balanceLabel()->text() : QString()));
            check(pads->valueDial() && pads->valueDial()->value() == 150,
                  QStringLiteral("BALANCE independente: nao mexe no VALUE (%1)")
                      .arg(pads->valueDial() ? pads->valueDial()->value() : -1));
            pads->balanceDial()->setValue(0);
            QTest::qWait(20);
            pads->masterDial()->setValue(100);
            QTest::qWait(30);
            check(pads->masterLabel() && pads->masterLabel()->text().contains(QStringLiteral("79%")),
                  QStringLiteral("MASTER independente: dial atualiza label (%1)")
                      .arg(pads->masterLabel() ? pads->masterLabel()->text() : QString()));
            check(pads->valueDial() && pads->valueDial()->value() == 150,
                  QStringLiteral("MASTER independente: nao mexe no VALUE (%1)")
                      .arg(pads->valueDial() ? pads->valueDial()->value() : -1));
            pads->masterDial()->setValue(127);
            QTest::qWait(20);
            QTest::mouseClick(pads->octaveLabel(), Qt::LeftButton);
            QTest::qWait(20);
            check(pads->valueTarget() == ui::PadsAuxPanel::ValueTarget::Bpm,
                  QStringLiteral("OCT/TR independentes: clique no label nao muda o alvo do VALUE"));
            // MIXER: clicar no fader do CH 9 (chIndex 8) seleciona o canal p/ o VALUE
            auto* mixer = findMixerPanel();
            check(mixer != nullptr, QStringLiteral("MixerPanel encontrado"));
            if (mixer) {
                auto* fader = mixer->midiChannelFader(8);
                check(fader != nullptr, QStringLiteral("fader do CH 9 acessivel"));
                if (fader) {
                    QTest::mouseClick(fader, Qt::LeftButton);
                    QTest::qWait(30);
                    check(pads->valueTarget() == ui::PadsAuxPanel::ValueTarget::MixerChannel &&
                              pads->valueTargetMixerChannel() == 8,
                          QStringLiteral("VALUE: clique no fader seleciona MIX CH 9"));
                    pads->valueDial()->setValue(64);
                    QTest::qWait(40);
                    check(mixer->midiChannelVolume(8) == 64,
                          QStringLiteral("VALUE (MIXER): girar muda o volume do CH 9 (%1)")
                              .arg(mixer->midiChannelVolume(8)));
                    mixer->nudgeMidiChannelVolume(8, 100);
                    QTest::qWait(20);
                }
            }
            if (spin) spin->setValue(300); // restaura BPM 300 das cenarios seguintes
            QTest::qWait(30);
        }
    }

    // (5) LIVE sem Korg: START bloqueado; FILL parado fica ARMADO (nao trava).
    win.setOperationMode(midi::OperationMode::LiveShow);
    win.setSimulateNoKorg(true); // em LiveShow a simulacao e forcada OFF
    check(!win.simulateNoKorg(), QStringLiteral("LiveShow trava a simulacao"));
    QTest::mouseClick(strip->mainButton(0), Qt::LeftButton); // garante parado/MAIN A
    QTest::qWait(30);
    QTest::mouseClick(strip->startStopButton(), Qt::LeftButton); // START (sem Korg)
    QTest::qWait(60);
    check(!win.korgPlaying(), QStringLiteral("LiveShow sem Korg: START nao inicia"));
    check(!strip->startStopButton()->isChecked(),
          QStringLiteral("LiveShow sem Korg: botao START/STOP volta a apagado"));
    win.clearSimulationLog();
    QTest::mouseClick(strip->fillButton(0), Qt::LeftButton); // FILL 1 parado (arma)
    QTest::qWait(60);
    check(win.activeKorgElement() == 6, QStringLiteral("parado: FILL 1 fica armado (id 6)"));
    check(ledOn(strip->fillButton(0)), QStringLiteral("parado: FILL 1 aceso (armado)"));
    check(!win.korgPlaying(), QStringLiteral("LIVE sem Korg: FILL nao inicia sozinho"));
    check(styleNameLabel && styleNameLabel->text() == initialName,
          QStringLiteral("nome do ritmo no LCD preservado no LIVE"));
    QTest::mouseClick(strip->mainButton(0), Qt::LeftButton); // volta para MAIN A
    QTest::qWait(30);
    check(win.activeKorgElement() == 0, QStringLiteral("LIVE: MAIN A volta a ficar ativo"));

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
