#pragma once

#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QSlider>
#include <QVariant>
#include <QVBoxLayout>

namespace prosound::ui {

/// Reusable DAW-style horizontal channel strip inside a card:
/// Top: Channel — Instrument label
/// Row: Fader with integrated VU meter + Clip LED + Solo (S) + Mute (M)
class ChannelStrip : public QFrame {
    Q_OBJECT

public:
    explicit ChannelStrip(const QString& chText, const QString& instText,
                          const QString& labelColor, bool withCardBorder = true,
                          QWidget* parent = nullptr)
        : QFrame(parent) {
        setObjectName(withCardBorder ? QStringLiteral("channelStripCard") : QStringLiteral("channelStripPlain"));

        auto* col = new QVBoxLayout(this);
        col->setContentsMargins(withCardBorder ? 6 : 6, withCardBorder ? 2 : 0, withCardBorder ? 6 : 0, withCardBorder ? 2 : 0);
        col->setSpacing(1);

        chPrefix_ = chText;
        titleLabel_ = new QLabel(instText.isEmpty() ? chText : QString("%1 — %2").arg(chText, instText), this);
        auto* lbl = titleLabel_;
        lbl->setObjectName("channelStripTitle");
        QString role = QStringLiteral("master");
        if (labelColor == QLatin1String("#90caf9")) role = QStringLiteral("mixer24");
        else if (labelColor == QLatin1String("#4fc3f7")) role = QStringLiteral("midi16");
        else if (labelColor == QLatin1String("#69f0ae")) role = QStringLiteral("voice");
        else if (labelColor == QLatin1String("#ffcc80")) role = QStringLiteral("pads");
        lbl->setProperty("stripRole", role);
        lbl->setCursor(Qt::PointingHandCursor);
        lbl->installEventFilter(this);

        auto* row = new QHBoxLayout();
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(6);

        auto* faderStack = new QGridLayout();
        faderStack->setContentsMargins(0, 0, 0, 0);

        meter_ = new QProgressBar(this);
        meter_->setRange(0, 100);
        meter_->setValue(0);
        meter_->setTextVisible(false);
        meter_->setFixedHeight(8);
        meter_->setObjectName("channelMeter");

        fader_ = new QSlider(Qt::Horizontal, this);
        fader_->setRange(0, 127);
        fader_->setValue(100);
        fader_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        fader_->setObjectName("channelFader");

        faderStack->addWidget(meter_, 0, 0);
        faderStack->addWidget(fader_, 0, 0);

        clipLed_ = new QFrame(this);
        clipLed_->setFixedSize(8, 16);
        clipLed_->setToolTip("Indicador de Clip (> 0 dB)");
        clipLed_->setObjectName("clipLed");

        soloBtn_ = new QPushButton("S", this);
        soloBtn_->setCheckable(true);
        soloBtn_->setFixedSize(24, 18);
        soloBtn_->setObjectName("soloBtn");

        muteBtn_ = new QPushButton("M", this);
        muteBtn_->setCheckable(true);
        muteBtn_->setFixedSize(24, 18);
        muteBtn_->setObjectName("muteBtn");

        row->addLayout(faderStack, 1);
        row->addWidget(clipLed_);
        row->addWidget(soloBtn_);
        row->addWidget(muteBtn_);

        col->addWidget(lbl);
        col->addLayout(row);

        connect(fader_, &QSlider::valueChanged, this, &ChannelStrip::volumeChanged);
        connect(fader_, &QSlider::sliderPressed, this, [this]() { emit focusRequested(); });
        connect(soloBtn_, &QPushButton::toggled, this, &ChannelStrip::soloToggled);
        connect(muteBtn_, &QPushButton::toggled, this, &ChannelStrip::muteToggled);
    }

signals:
    void volumeChanged(int value0To127);
    void muteToggled(bool muted);
    void soloToggled(bool soloed);
    void presetPickRequested();
    void focusRequested(); ///< usuario tocou no fader (seleciona o canal como alvo do VALUE)

public:
    void resetMuteSolo() {
        soloBtn_->setChecked(false);
        muteBtn_->setChecked(false);
    }

    void setInstrumentName(const QString& name) {
        if (titleLabel_) {
            titleLabel_->setText(name.isEmpty() ? chPrefix_ : QString("%1 — %2").arg(chPrefix_, name));
        }
    }

    void setMeterLevel(int percent) {
        if (meter_) {
            meter_->setValue(percent < 0 ? 0 : (percent > 100 ? 100 : percent));
        }
    }

    void setVolume(int value0To127) {
        if (fader_) {
            const int clamped = value0To127 < 0 ? 0 : (value0To127 > 127 ? 127 : value0To127);
            fader_->blockSignals(true);
            fader_->setValue(clamped);
            fader_->blockSignals(false);
        }
    }

    int volume() const { return fader_ ? fader_->value() : 0; }
    QSlider* fader() const noexcept { return fader_; }

    void setMuted(bool muted) {
        if (muteBtn_) {
            muteBtn_->blockSignals(true);
            muteBtn_->setChecked(muted);
            muteBtn_->blockSignals(false);
        }
    }

    void setSoloed(bool soloed) {
        if (soloBtn_) {
            soloBtn_->blockSignals(true);
            soloBtn_->setChecked(soloed);
            soloBtn_->blockSignals(false);
        }
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == titleLabel_ && event->type() == QEvent::MouseButtonPress) {
            emit presetPickRequested();
            return true;
        }
        return QFrame::eventFilter(watched, event);
    }

private:
    QString chPrefix_;
    QLabel* titleLabel_{nullptr};
    QSlider* fader_{nullptr};
    QProgressBar* meter_{nullptr};
    QFrame* clipLed_{nullptr};
    QPushButton* soloBtn_{nullptr};
    QPushButton* muteBtn_{nullptr};
};

} // namespace prosound::ui
