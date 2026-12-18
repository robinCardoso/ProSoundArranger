#include "ui/widgets/HwStripButton.hpp"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>

namespace prosound::ui {

namespace {
QString ledRoleForColor(const QString& c) {
    if (c == QLatin1String("#29b6f6")) return QStringLiteral("blue");
    if (c == QLatin1String("#ffa726")) return QStringLiteral("amber");
    if (c == QLatin1String("#ef5350")) return QStringLiteral("red");
    if (c == QLatin1String("#66bb6a")) return QStringLiteral("green");
    if (c == QLatin1String("#90caf9")) return QStringLiteral("ice");
    if (c == QLatin1String("#4fc3f7")) return QStringLiteral("sky");
    if (c == QLatin1String("#ffb74d")) return QStringLiteral("orange");
    if (c == QLatin1String("#ffee58")) return QStringLiteral("yellow");
    if (c == QLatin1String("#80cbc4")) return QStringLiteral("teal");
    return QStringLiteral("cyan");
}

void setLed(QFrame* led, bool on) {
    if (!led) return;
    led->setProperty("ledOn", on);
    led->style()->unpolish(led);
    led->style()->polish(led);
}
} // namespace

HwStripButton::HwStripButton(const QString& text, const QString& ledColor,
                             Mode mode, QWidget* parent)
    : QWidget(parent), mode_(mode) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto* col = new QVBoxLayout(this);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(4);

    label_ = new QLabel(text, this);
    label_->setAlignment(Qt::AlignCenter);
    label_->setObjectName(QStringLiteral("hwStripLabel"));
    label_->setMinimumWidth(label_->sizeHint().width() + 2);

    btn_ = new QPushButton(QString(), this);
    btn_->setCheckable(mode == Mode::Toggle);
    btn_->setMinimumHeight(34);
    btn_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    btn_->setObjectName(QStringLiteral("hwStripBtn"));

    auto* ledLayout = new QHBoxLayout(btn_);
    ledLayout->setContentsMargins(10, 0, 10, 0);
    led_ = new QFrame(btn_);
    led_->setFixedHeight(5);
    led_->setAttribute(Qt::WA_TransparentForMouseEvents);
    led_->setObjectName(QStringLiteral("hwLed"));
    led_->setProperty("ledRole", ledRoleForColor(ledColor));
    setLed(led_, false);
    ledLayout->addWidget(led_);

    col->addWidget(label_);
    col->addWidget(btn_);

    if (mode == Mode::Toggle) {
        connect(btn_, &QPushButton::toggled, this, [this](bool on) {
            setLed(led_, on);
            emit toggled(on);
        });
    } else {
        connect(btn_, &QPushButton::pressed, this, [this]() { setLed(led_, true); });
        connect(btn_, &QPushButton::released, this, [this]() { setLed(led_, false); });
    }
    connect(btn_, &QPushButton::clicked, this, &HwStripButton::clicked);
}

bool HwStripButton::isChecked() const noexcept {
    return btn_ && btn_->isChecked();
}

void HwStripButton::setChecked(bool on) {
    if (!btn_) return;
    btn_->blockSignals(true);
    btn_->setChecked(on);
    btn_->blockSignals(false);
    setLed(led_, on);
}

void HwStripButton::setAvailable(bool available) {
    if (btn_) btn_->setEnabled(available);
    if (!available) setLed(led_, false);
}

} // namespace prosound::ui
