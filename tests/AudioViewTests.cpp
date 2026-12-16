#include "ui/lcd/AudioView.hpp"

#include <QApplication>
#include <QGraphicsProxyWidget>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QPushButton>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QtTest/QTest>
#include <cassert>
#include <iostream>

using namespace prosound::ui;

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);

    auto* audioView = new AudioView();
    audioView->resize(680, 460);

    QGraphicsScene scene;
    scene.setStickyFocus(true);
    auto* proxy = scene.addWidget(audioView);
    assert(proxy != nullptr);
    proxy->setFocusPolicy(Qt::StrongFocus);

    QGraphicsView view(&scene);
    view.resize(700, 480);
    view.show();
    QApplication::processEvents();

    auto findBtnByText = [audioView](const QString& text) -> QPushButton* {
        for (auto* btn : audioView->findChildren<QPushButton*>()) {
            if (btn->text() == text) {
                return btn;
            }
        }
        return nullptr;
    };

    auto* tab1 = findBtnByText("Áudio / Motor");
    auto* tab2 = findBtnByText("Portas MIDI");
    auto* tab3 = findBtnByText("Korg SysEx / Learn");
    auto* internalBtn = findBtnByText("Internal SF2");
    auto* korgBtn = findBtnByText("External Korg MIDI");
    auto* applyBtn = findBtnByText("Aplicar");
    auto* stack = audioView->findChild<QStackedWidget*>();

    assert(tab1 && tab2 && tab3 && internalBtn && korgBtn && applyBtn && stack);
    assert(stack->currentIndex() == 0);

    // Helper: click through QGraphicsView::viewport() -> QGraphicsScene -> QGraphicsProxyWidget
    auto clickThroughScene = [&](QWidget* target) {
        const QPoint localCenter = target->rect().center();
        const QPoint widgetPos = target->mapTo(audioView, localCenter);
        const QPointF scenePos = proxy->mapToScene(widgetPos);
        const QPoint viewPos = view.mapFromScene(scenePos);
        QTest::mouseClick(view.viewport(), Qt::LeftButton, Qt::NoModifier, viewPos);
        QApplication::processEvents();
    };

    // 1. Sub-tab switching via real QGraphicsView viewport clicks
    clickThroughScene(tab2);
    assert(stack->currentIndex() == 1);

    clickThroughScene(tab3);
    assert(stack->currentIndex() == 2);

    clickThroughScene(tab1);
    assert(stack->currentIndex() == 0);

    // 2. OutputTarget buttons via real QGraphicsView viewport clicks
    QSignalSpy targetSpy(audioView, &AudioView::outputTargetSelected);
    clickThroughScene(korgBtn);
    clickThroughScene(internalBtn);
    assert(targetSpy.count() == 2);
    assert(targetSpy.at(0).at(0).toInt() == 1);
    assert(targetSpy.at(1).at(0).toInt() == 0);

    // 3. Aplicar button via real QGraphicsView viewport click
    QSignalSpy applySpy(audioView, &AudioView::applyAudioConfigRequested);
    clickThroughScene(applyBtn);
    assert(applySpy.count() == 1);

    std::cout << "AudioViewTests passed!\n";
    return 0;
}
