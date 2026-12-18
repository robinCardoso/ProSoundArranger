#include "ui/widgets/RoundKnob.hpp"
#include "ui/ThemeLoader.hpp"

#include <QPainter>
#include <QPen>

#include <algorithm>
#include <cmath>

namespace prosound::ui {

RoundKnob::RoundKnob(QWidget* parent) : QDial(parent) {
    setNotchesVisible(false);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setMinimumSize(36, 36);
}

void RoundKnob::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal half = static_cast<qreal>(std::min(width(), height())) / 2.0;
    const QPointF c(width() / 2.0, height() / 2.0);
    const qreal arcR = std::max(6.0, half - 7.0);
    const QRectF r(c.x() - arcR, c.y() - arcR, arcR * 2.0, arcR * 2.0);

    const int range = maximum() - minimum();
    const qreal frac = (range > 0) ? static_cast<qreal>(value() - minimum()) / range : 0.0;

    // Qt drawArc: 0 = 3h, positivos no sentido anti-horario; 225 = baixo-esquerda.
    const int startAngle = 225;
    const int spanAngle = -270;

    // Trilho
    QPen track(ThemeLoader::color(QStringLiteral("cor.knob.trilha"), QColor(0x3a, 0x45, 0x52)),
               4.0, Qt::SolidLine, Qt::RoundCap);
    p.setPen(track);
    p.drawArc(r, startAngle * 16, spanAngle * 16);

    // Arco ativo (cor accent)
    QPen active(ThemeLoader::color(QStringLiteral("cor.knob.ativo"), QColor(0x29, 0xb6, 0xf6)),
                4.0, Qt::SolidLine, Qt::RoundCap);
    p.setPen(active);
    p.drawArc(r, startAngle * 16, static_cast<int>(spanAngle * frac * 16));

    // Ticks (pontinhos ao redor)
    p.setPen(Qt::NoPen);
    p.setBrush(ThemeLoader::color(QStringLiteral("cor.knob.corpo"), QColor(0x5c, 0x6b, 0x7a)));
    for (int i = 0; i <= 10; ++i) {
        const qreal a = (225.0 - 270.0 * static_cast<qreal>(i) / 10.0) * M_PI / 180.0;
        const QPointF pt(c.x() + (arcR + 4.0) * std::cos(a),
                         c.y() - (arcR + 4.0) * std::sin(a));
        p.drawEllipse(pt, 1.1, 1.1);
    }

    // Corpo do knob
    const qreal knobR = std::max(5.0, arcR * 0.62);
    p.setBrush(ThemeLoader::color(QStringLiteral("cor.knob.topo"), QColor(0xd7, 0xdf, 0xe6)));
    p.setPen(QPen(ThemeLoader::color(QStringLiteral("cor.knob.borda"), QColor(0x20, 0x26, 0x2e)), 2.0));
    p.drawEllipse(c, knobR, knobR);

    // Ponteiro
    const qreal a = (225.0 - 270.0 * frac) * M_PI / 180.0;
    const QPointF dir(std::cos(a), -std::sin(a));
    QPen ptr(ThemeLoader::color(QStringLiteral("cor.knob.ponteiro"), QColor(0x1b, 0x1e, 0x23)),
             3.0, Qt::SolidLine, Qt::RoundCap);
    p.setPen(ptr);
    p.drawLine(c + dir * (knobR * 0.30), c + dir * (knobR - 2.5));
    p.setBrush(ThemeLoader::color(QStringLiteral("cor.knob.centro"), QColor(0x55, 0x62, 0x72)));
    p.setPen(Qt::NoPen);
    p.drawEllipse(c, 2.2, 2.2);
}

} // namespace prosound::ui
