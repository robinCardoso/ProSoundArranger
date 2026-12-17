// P2.3 - Botoes de secao do RhythmStrip (modo Korg): disponibilidade,
// ativo/pendente (aceso/piscando), elementSelected e modo Yamaha intacto.
#include "ui/widgets/RhythmStrip.hpp"

#include <cassert>
#include <iostream>

#include <QApplication>
#include <QFrame>
#include <QPushButton>
#include <QSignalSpy>
#include <QTest>
#include <QVector>

using namespace prosound::ui;

namespace {
bool ledOn(QPushButton* b) {
    if (!b) return false;
    if (auto* led = b->findChild<QFrame*>(QStringLiteral("hwLed"))) {
        return led->property("ledOn").toBool();
    }
    return false;
}

QVector<bool> allAvail(bool value) {
    QVector<bool> v(15, value);
    return v;
}
} // namespace

int main(int argc, char** argv) {
    // Plataforma padrao (o plugin "offscreen" nao existe no runtime MinGW aqui).
    QApplication app(argc, argv);

    RhythmStrip strip;

    // 1. Sem ritmo -> todas as secoes desabilitadas.
    strip.setStyleLoaded(false);
    assert(!strip.introButton(0)->isEnabled());
    assert(!strip.mainButton(0)->isEnabled());
    assert(!strip.fillButton(0)->isEnabled());
    assert(!strip.breakButton()->isEnabled());
    assert(!strip.endingButton(0)->isEnabled());

    // 2. Com ritmo + modo Korg: disponibilidade por elemento.
    strip.setStyleLoaded(true);
    strip.setKorgElementMode(true);
    QVector<bool> avail = allAvail(true);
    avail[6] = false; // Fill1 ausente
    strip.setElementAvailability(avail);
    assert(strip.fillButton(0)->isEnabled() == false); // FILL 1 desabilitado
    assert(strip.fillButton(1)->isEnabled() == true);  // FILL 2 ok
    assert(strip.mainButton(0)->isEnabled() == true);

    // 3. Ritmo sem NENHUM FILL -> os 4 FILL desabilitados.
    QVector<bool> noFill = allAvail(true);
    noFill[6] = noFill[7] = noFill[13] = noFill[14] = false;
    strip.setElementAvailability(noFill);
    for (int i = 0; i < 4; ++i) {
        assert(strip.fillButton(i)->isEnabled() == false);
    }
    strip.setElementAvailability(allAvail(true));

    // 4. Ativo = aceso (MAIN A) e o resto apagado.
    strip.setActiveElement(0); // MAIN A (Var1)
    assert(strip.mainButton(0)->isChecked());
    assert(ledOn(strip.mainButton(0)) == true);
    assert(ledOn(strip.mainButton(1)) == false);

    // 5. Pendente = pisca: o LED alterna com o timer (~80 ms). Observa ambos
    //    os estados numa janela, sem depender da paridade de toggles.
    strip.setPendingElement(6); // FILL 1 (Fill1)
    assert(ledOn(strip.fillButton(0)) == true);
    bool sawOn = false, sawOff = false;
    for (int i = 0; i < 20; ++i) { // ~400 ms
        if (ledOn(strip.fillButton(0))) sawOn = true; else sawOff = true;
        QTest::qWait(20);
    }
    assert(sawOn && sawOff); // piscou (viu ligado e desligado)

    // 6. Ao aplicar (ativo) e limpar o pendente -> aceso estavel, sem pisca.
    strip.setActiveElement(6);
    strip.setPendingElement(-1);
    assert(ledOn(strip.fillButton(0)) == true);
    const bool steady = ledOn(strip.fillButton(0));
    QTest::qWait(200);
    assert(ledOn(strip.fillButton(0)) == steady); // nao pisca mais
    strip.setActiveElement(0);

    // 7. Modo Korg: clique emite elementSelected(id) e NAO emite variationSelected.
    QSignalSpy elemSpy(&strip, &RhythmStrip::elementSelected);
    QSignalSpy varSpy(&strip, &RhythmStrip::variationSelected);
    QSignalSpy fillSpy(&strip, &RhythmStrip::fillTriggered);
    QTest::mouseClick(strip.mainButton(1), Qt::LeftButton); // MAIN B -> Var2 (id 1)
    assert(elemSpy.count() == 1);
    assert(elemSpy.takeFirst().at(0).toInt() == 1);
    assert(varSpy.count() == 0);
    QTest::mouseClick(strip.fillButton(0), Qt::LeftButton); // FILL 1 -> id 6
    assert(elemSpy.count() == 1);
    assert(elemSpy.takeFirst().at(0).toInt() == 6);
    assert(fillSpy.count() == 0);
    QTest::mouseClick(strip.endingButton(0), Qt::LeftButton); // END 1 -> id 8
    assert(elemSpy.count() == 1);
    assert(elemSpy.takeFirst().at(0).toInt() == 8);

    // 8. Modo Yamaha (korg off): mantem variationSelected/fillTriggered e NAO emite elementSelected.
    strip.setKorgElementMode(false);
    QTest::mouseClick(strip.mainButton(2), Qt::LeftButton); // MAIN C -> variationSelected(2)
    assert(varSpy.count() == 1);
    assert(varSpy.takeFirst().at(0).toInt() == 2);
    assert(elemSpy.count() == 0);
    QTest::mouseClick(strip.fillButton(1), Qt::LeftButton); // FILL 2 -> fillTriggered(2)
    assert(fillSpy.count() == 1);
    assert(fillSpy.takeFirst().at(0).toInt() == 2);
    assert(elemSpy.count() == 0);

    // 9. AUTO FILL accessor + texto de MAIN no modo Korg (sem caminho Yamaha).
    strip.setKorgElementMode(true);
    assert(strip.autoFillButton() != nullptr);
    strip.autoFillButton()->setChecked(true);
    assert(strip.autoFillEnabled() == true);
    strip.autoFillButton()->setChecked(false);
    assert(strip.autoFillEnabled() == false);

    QSignalSpy textSpy(&strip, &RhythmStrip::sectionLabelRequested);
    QTest::mouseClick(strip.mainButton(2), Qt::LeftButton); // MAIN C
    bool sawMainC = false, sawAutoFillText = false;
    for (const auto& a : textSpy) {
        const QString t = a.at(0).toString();
        if (t.contains(QStringLiteral("MAIN C"))) sawMainC = true;
        if (t.contains(QStringLiteral("AUTO FILL"))) sawAutoFillText = true;
    }
    assert(sawMainC);
    assert(!sawAutoFillText); // texto Yamaha removido no modo Korg

    std::cout << "RhythmStripElementTests: ALL PASSED\n";
    return 0;
}
