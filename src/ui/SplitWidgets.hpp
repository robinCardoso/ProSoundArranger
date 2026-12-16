#pragma once

#include <QColor>
#include <QMouseEvent>
#include <QPainter>
#include <QString>
#include <QWidget>
#include <algorithm>
#include <array>

namespace prosound::ui {

struct SplitZone {
    QString name;
    QColor color;
    int minNote{21};  // A0
    int maxNote{108}; // C8
    bool enabled{true};
};

inline QString midiNoteName(int note) {
    static constexpr std::array<const char*, 12> kNames = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    const int clamped = std::clamp(note, 21, 108);
    const int octave = (clamped / 12) - 1;
    return QString("%1%2").arg(kNames[clamped % 12]).arg(octave);
}

/// 88-key visual piano (A0 = 21 .. C8 = 108) with colored zone overlays.
class Piano88Widget : public QWidget {
    Q_OBJECT
public:
    explicit Piano88Widget(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumHeight(54);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void setZones(const std::array<SplitZone, 5>& zones) {
        zones_ = zones;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, false);

        const int w = width();
        const int h = height();
        const int keyTop = 2;
        const int keyH = h - 4;

        p.fillRect(rect(), QColor("#0d1117"));

        auto isBlack = [](int midi) {
            const int m = midi % 12;
            return m == 1 || m == 3 || m == 6 || m == 8 || m == 10;
        };

        // 52 white keys
        const double whiteW = static_cast<double>(w) / 52.0;
        int whiteIdx = 0;
        for (int n = 21; n <= 108; ++n) {
            if (!isBlack(n)) {
                const QRectF r(whiteIdx * whiteW, keyTop, whiteW - 0.5, keyH);
                p.fillRect(r, QColor("#e8ecf2"));
                p.setPen(QColor("#262b33"));
                p.drawRect(r);
                ++whiteIdx;
            }
        }

        // 36 black keys
        whiteIdx = 0;
        for (int n = 21; n <= 108; ++n) {
            if (!isBlack(n)) {
                ++whiteIdx;
            } else {
                const double bx = (whiteIdx - 0.32) * whiteW;
                const QRectF r(bx, keyTop, whiteW * 0.64, keyH * 0.62);
                p.fillRect(r, QColor("#181b20"));
            }
        }
    }

private:
    std::array<SplitZone, 5> zones_{};
};

/// Draggable dual-handle range bar aligned to 88 keys (21..108).
class RangeBarWidget : public QWidget {
    Q_OBJECT
public:
    explicit RangeBarWidget(const QColor& color, int minNote, int maxNote, QWidget* parent = nullptr)
        : QWidget(parent), color_(color), minNote_(minNote), maxNote_(maxNote) {
        setMinimumHeight(24);
        setCursor(Qt::SizeHorCursor);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

    void setRange(int minNote, int maxNote) {
        minNote_ = std::clamp(minNote, 21, 108);
        maxNote_ = std::clamp(maxNote, minNote_, 108);
        update();
    }

    int minNote() const noexcept { return minNote_; }
    int maxNote() const noexcept { return maxNote_; }

signals:
    void rangeChanged(int minNote, int maxNote);

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRectF track(2, 3, width() - 4, height() - 6);
        p.setPen(QPen(QColor("#2a3240"), 1));
        p.setBrush(QColor("#11151c"));
        p.drawRoundedRect(track, 4, 4);

        const double x1 = track.left() + ((minNote_ - 21) / 87.0) * track.width();
        const double x2 = track.left() + ((maxNote_ - 21) / 87.0) * track.width();
        const QRectF bar(x1, track.top() + 1, std::max(10.0, x2 - x1), track.height() - 2);

        QColor fill = color_;
        fill.setAlpha(150);
        p.setPen(QPen(color_, 1.5));
        p.setBrush(fill);
        p.drawRoundedRect(bar, 3, 3);

        // Handles
        p.setBrush(QColor("#ffffff"));
        p.drawRoundedRect(QRectF(x1 - 3, track.top(), 6, track.height()), 2, 2);
        p.drawRoundedRect(QRectF(x2 - 3, track.top(), 6, track.height()), 2, 2);

        // Note range text
        p.setPen(QColor("#ffffff"));
        p.setFont(QFont("Segoe UI", 8, QFont::Bold));
        p.drawText(track, Qt::AlignCenter, QString("%1 — %2").arg(midiNoteName(minNote_), midiNoteName(maxNote_)));
    }

    void mousePressEvent(QMouseEvent* e) override {
        const double x = e->position().x();
        const double w = std::max(1.0, static_cast<double>(width() - 4));
        const double x1 = 2.0 + ((minNote_ - 21) / 87.0) * w;
        const double x2 = 2.0 + ((maxNote_ - 21) / 87.0) * w;
        if (std::abs(x - x1) <= 10.0) {
            dragMode_ = DragMode::Left;
        } else if (std::abs(x - x2) <= 10.0) {
            dragMode_ = DragMode::Right;
        } else {
            dragMode_ = (std::abs(x - x1) < std::abs(x - x2)) ? DragMode::Left : DragMode::Right;
            updateFromX(x);
        }
    }

    void mouseMoveEvent(QMouseEvent* e) override {
        if (dragMode_ != DragMode::None) {
            updateFromX(e->position().x());
        }
    }

    void mouseReleaseEvent(QMouseEvent*) override {
        dragMode_ = DragMode::None;
    }

private:
    enum class DragMode { None, Left, Right };

    void updateFromX(double x) {
        const double w = std::max(1.0, static_cast<double>(width() - 4));
        const int note = std::clamp(21 + static_cast<int>(std::round(((x - 2.0) / w) * 87.0)), 21, 108);
        if (dragMode_ == DragMode::Left) {
            minNote_ = std::min(note, maxNote_);
        } else if (dragMode_ == DragMode::Right) {
            maxNote_ = std::max(note, minNote_);
        }
        update();
        emit rangeChanged(minNote_, maxNote_);
    }

    QColor color_;
    int minNote_;
    int maxNote_;
    DragMode dragMode_{DragMode::None};
};

} // namespace prosound::ui
