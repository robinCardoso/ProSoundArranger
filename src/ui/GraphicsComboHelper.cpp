#include "ui/GraphicsComboHelper.hpp"

#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QGraphicsProxyWidget>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QMenu>
#include <QMouseEvent>
#include <QPointer>
#include <QTimer>
#include <QVariant>
#include <QWidget>

namespace prosound::ui {

namespace {

class GraphicsComboPopupFilter : public QObject {
public:
    explicit GraphicsComboPopupFilter(QComboBox* combo) : QObject(combo), combo_(combo) {}

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched != combo_ || event->type() != QEvent::MouseButtonPress) {
            return QObject::eventFilter(watched, event);
        }
        auto* me = static_cast<QMouseEvent*>(event);
        if (me->button() != Qt::LeftButton) {
            return QObject::eventFilter(watched, event);
        }
        if (!combo_->isEnabled() || combo_->count() == 0) {
            return true;
        }
        if (isPopupOpen_ || activeMenu_ || QApplication::activePopupWidget() != nullptr) {
            return true;
        }

        isPopupOpen_ = true;
        auto* menu = new QMenu();
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->setObjectName("audioComboMenu");
        menu->setMinimumWidth(combo_->width());
        activeMenu_ = menu;

        for (int i = 0; i < combo_->count(); ++i) {
            QAction* act = menu->addAction(combo_->itemText(i));
            act->setCheckable(true);
            act->setChecked(i == combo_->currentIndex());
            QObject::connect(act, &QAction::triggered, combo_, [this, i]() {
                combo_->setCurrentIndex(i);
            });
        }
        QObject::connect(menu, &QMenu::aboutToHide, this, [this]() {
            QTimer::singleShot(120, this, [this]() {
                isPopupOpen_ = false;
            });
        });

        QPoint globalPos = combo_->mapToGlobal(combo_->rect().bottomLeft());
        if (QWidget* rootWin = combo_->window()) {
            if (QGraphicsProxyWidget* proxy = rootWin->graphicsProxyWidget()) {
                if (QGraphicsScene* sc = proxy->scene(); sc && !sc->views().isEmpty()) {
                    QGraphicsView* gv = sc->views().first();
                    const QPoint rootPos = combo_->mapTo(rootWin, combo_->rect().bottomLeft());
                    const QPointF scenePos = proxy->mapToScene(rootPos);
                    const QPoint viewPos = gv->mapFromScene(scenePos);
                    globalPos = gv->viewport()->mapToGlobal(viewPos);
                }
            }
        }
        QTimer::singleShot(0, combo_, [menu, globalPos]() {
            if (menu) {
                menu->popup(globalPos);
            }
        });
        return true;
    }

private:
    QComboBox* combo_{nullptr};
    QPointer<QMenu> activeMenu_;
    bool isPopupOpen_{false};
};

} // namespace

void GraphicsComboHelper::installOnCombo(QComboBox* combo) {
    if (!combo) return;
    if (combo->property("_prosoundComboFilterInstalled").toBool()) return;
    combo->setProperty("_prosoundComboFilterInstalled", true);
    combo->setFocusPolicy(Qt::StrongFocus);
    combo->installEventFilter(new GraphicsComboPopupFilter(combo));
}

void GraphicsComboHelper::installOnAllCombos(QWidget* root) {
    if (!root) return;
    for (auto* combo : root->findChildren<QComboBox*>()) {
        installOnCombo(combo);
    }
}

} // namespace prosound::ui
