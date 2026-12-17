#include "ui/widgets/RhythmStrip.hpp"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QTimer>
#include <QVariant>
#include <QVBoxLayout>

namespace prosound::ui {

namespace {
void forceLed(QPushButton* btn, bool on) {
    if (!btn) return;
    if (auto* led = btn->findChild<QFrame*>(QStringLiteral("hwLed"))) {
        led->setProperty("ledOn", on);
        led->style()->unpolish(led);
        led->style()->polish(led);
    }
}

void repolish(QWidget* w) {
    if (!w) return;
    w->style()->unpolish(w);
    w->style()->polish(w);
}
} // namespace

RhythmStrip::RhythmStrip(QWidget* parent) : QFrame(parent) {
    setObjectName("bottomStrip");
    auto* bottomLayout = new QHBoxLayout(this);
    bottomLayout->setContentsMargins(12, 8, 12, 8);
    bottomLayout->setSpacing(8);

    auto makeStripButton = [this, &bottomLayout](const QString& text, const QString& ledColor, bool checkable = false) {
        auto* container = new QWidget(this);
        container->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        auto* col = new QVBoxLayout(container);
        col->setContentsMargins(0, 0, 0, 0);
        col->setSpacing(4);

        auto* lbl = new QLabel(text, container);
        lbl->setAlignment(Qt::AlignCenter);
        lbl->setObjectName("hwStripLabel");
        lbl->setMinimumWidth(lbl->sizeHint().width() + 2);

        auto* btn = new QPushButton("", container);
        btn->setCheckable(checkable);
        btn->setMinimumHeight(34);
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        btn->setObjectName("hwStripBtn");

        auto* ledLayout = new QHBoxLayout(btn);
        ledLayout->setContentsMargins(10, 0, 10, 0);
        auto* led = new QFrame(btn);
        led->setFixedHeight(5);
        led->setAttribute(Qt::WA_TransparentForMouseEvents);
        led->setObjectName("hwLed");
        QString ledRole = QStringLiteral("cyan");
        if (ledColor == QLatin1String("#29b6f6")) ledRole = QStringLiteral("blue");
        else if (ledColor == QLatin1String("#ffa726")) ledRole = QStringLiteral("amber");
        else if (ledColor == QLatin1String("#ef5350")) ledRole = QStringLiteral("red");
        else if (ledColor == QLatin1String("#66bb6a")) ledRole = QStringLiteral("green");
        else if (ledColor == QLatin1String("#90caf9")) ledRole = QStringLiteral("ice");
        else if (ledColor == QLatin1String("#4fc3f7")) ledRole = QStringLiteral("sky");
        else if (ledColor == QLatin1String("#ffb74d")) ledRole = QStringLiteral("orange");
        else if (ledColor == QLatin1String("#ffee58")) ledRole = QStringLiteral("yellow");
        else if (ledColor == QLatin1String("#80cbc4")) ledRole = QStringLiteral("teal");
        led->setProperty("ledRole", ledRole);
        auto updateLed = [led](bool on) {
            led->setProperty("ledOn", on);
            led->style()->unpolish(led);
            led->style()->polish(led);
        };
        updateLed(false);
        if (checkable) {
            connect(btn, &QPushButton::toggled, btn, updateLed);
        } else {
            connect(btn, &QPushButton::pressed, btn, [updateLed]() { updateLed(true); });
            connect(btn, &QPushButton::released, btn, [updateLed]() { updateLed(false); });
        }
        ledLayout->addWidget(led);

        col->addWidget(lbl);
        col->addWidget(btn);
        bottomLayout->addWidget(container);
        return btn;
    };

    for (int i = 0; i < 3; ++i) {
        introButtons_[i] = makeStripButton(QString("INTRO %1").arg(i + 1), "#80deea", true);
        connect(introButtons_[i], &QPushButton::toggled, this, [this, i](bool checked) {
            if (checked) {
                emit sectionLabelRequested(QString("Seção: INTRO %1").arg(i + 1));
            }
        });
    }

    bottomLayout->addSpacing(14);

    auto* mainGroup = new QButtonGroup(this);
    mainGroup->setExclusive(true);
    for (int i = 0; i < 4; ++i) {
        const QChar varChar = QChar('A' + i);
        mainButtons_[i] = makeStripButton(QString("MAIN %1").arg(varChar), "#29b6f6", true);
        mainGroup->addButton(mainButtons_[i], i);
        connect(mainButtons_[i], &QPushButton::clicked, this, [this, i, varChar]() {
            const bool autoFill = autoFillButton_ && autoFillButton_->isChecked();
            if (korgMode_) {
                // Korg: o texto reflete a troca real de secao (sem o caminho Yamaha).
                emit sectionLabelRequested(QString("Seção: MAIN %1").arg(varChar));
                return;
            }
            emit variationSelected(i, autoFill);
            if (autoFill) {
                emit sectionLabelRequested(QString("Seção: AUTO FILL -> MAIN %1").arg(varChar));
            } else {
                emit sectionLabelRequested(QString("Guitar Pop (MAIN %1)").arg(varChar));
            }
        });
    }
    mainButtons_[0]->setChecked(true);

    bottomLayout->addSpacing(14);

    autoFillButton_ = makeStripButton("AUTO FILL", "#ffd600", true);
    for (int i = 0; i < 4; ++i) {
        fillButtons_[i] = makeStripButton(QString("FILL %1").arg(i + 1), "#ffd600", false);
        connect(fillButtons_[i], &QPushButton::clicked, this, [this, i]() {
            if (!korgMode_) {
                emit fillTriggered(i + 1);
            }
            emit sectionLabelRequested(QString("Seção: FILL %1 acionado").arg(i + 1));
        });
    }
    breakButton_ = makeStripButton("BREAK", "#ba68c8", true);

    bottomLayout->addSpacing(14);

    for (int i = 0; i < 3; ++i) {
        endingButtons_[i] = makeStripButton(QString("END %1").arg(i + 1), "#e0e0e0", true);
        connect(endingButtons_[i], &QPushButton::toggled, this, [this, i](bool checked) {
            if (checked) {
                emit sectionLabelRequested(QString("Seção: END %1").arg(i + 1));
            }
        });
    }

    // Registro das secoes (id do KorgStyleElementId) + elemento clicavel no modo Korg.
    auto reg = [this](int elementId, QPushButton* b, bool checkable) {
        sectionButtons_.push_back(SectionButton{elementId, b, checkable});
        connect(b, &QPushButton::clicked, this, [this, elementId]() {
            if (korgMode_) emit elementSelected(elementId);
        });
    };
    for (int i = 0; i < 3; ++i) reg(i == 2 ? 11 : 4 + i, introButtons_[i], true); // Intro1=4,Intro2=5,Intro3=11
    for (int i = 0; i < 4; ++i) reg(i, mainButtons_[i], true);                    // Var1..4 = 0..3
    {
        static const int kFillId[4] = {6, 7, 13, 14}; // Fill1,Fill2,Fill3,Fill4
        for (int i = 0; i < 4; ++i) reg(kFillId[i], fillButtons_[i], false);
    }
    reg(10, breakButton_, true); // Break
    {
        static const int kEndId[3] = {8, 9, 12}; // Ending1,Ending2,Ending3
        for (int i = 0; i < 3; ++i) reg(kEndId[i], endingButtons_[i], true);
    }

    elementAvail_.fill(true, 15);
    blinkTimer_ = new QTimer(this);
    blinkTimer_->setInterval(80); // 50-100 ms
    connect(blinkTimer_, &QTimer::timeout, this, &RhythmStrip::applyBlinkTick);

    bottomLayout->addSpacing(14);
    syncStartButton_ = makeStripButton("SYNC START", "#ffb300", true);
    connect(syncStartButton_, &QPushButton::toggled, this, &RhythmStrip::syncStartToggled);
    startStopButton_ = makeStripButton("START / STOP", "#66bb6a", true);
    accompButton_ = makeStripButton("ACCOMP", "#66bb6a", true);
    accompButton_->setObjectName("hwAccompBtn");
    accompButton_->setChecked(true); // padrao ON (gera acompanhamento)
    connect(accompButton_, &QPushButton::toggled, this, &RhythmStrip::accompToggled);
    fadeButton_ = makeStripButton("FADE", "#ffb300", false);
    fadeButton_->setObjectName("hwFadeBtn");
    connect(fadeButton_, &QPushButton::clicked, this, &RhythmStrip::fadeRequested);
    tapResetButton_ = makeStripButton("TAP/RESET", "#ffb300", false);
    tapResetButton_->setObjectName("hwTapResetBtn");
    connect(tapResetButton_, &QPushButton::clicked, this, &RhythmStrip::tapResetRequested);

    connect(breakButton_, &QPushButton::toggled, this, [this](bool checked) {
        if (checked) {
            emit sectionLabelRequested("Seção: BREAK");
        }
    });
    connect(startStopButton_, &QPushButton::toggled, this, &RhythmStrip::playToggled);
}

bool RhythmStrip::autoFillEnabled() const noexcept {
    return autoFillButton_ && autoFillButton_->isChecked();
}

void RhythmStrip::setStyleLoaded(bool loaded) {
    loaded_ = loaded;
    auto enable = [loaded](QPushButton* b) {
        if (b) {
            b->setEnabled(loaded);
        }
    };
    enable(autoFillButton_);
    enable(syncStartButton_);
    enable(accompButton_);
    enable(startStopButton_);
    enable(fadeButton_);
    enable(tapResetButton_);
    if (!loaded && startStopButton_ && startStopButton_->isChecked()) {
        startStopButton_->setChecked(false);
    }
    refreshSectionVisuals();
}

void RhythmStrip::setKorgElementMode(bool on) {
    korgMode_ = on;
    refreshSectionVisuals();
}

void RhythmStrip::setElementAvailability(const QVector<bool>& availableByElement) {
    elementAvail_ = availableByElement;
    if (elementAvail_.size() < 15) {
        elementAvail_.resize(15);
    }
    refreshSectionVisuals();
}

void RhythmStrip::setActiveElement(int elementId) {
    activeElem_ = elementId;
    for (const SectionButton& sb : sectionButtons_) {
        if (sb.checkable && sb.button) {
            sb.button->setChecked(sb.elementId == elementId);
        }
    }
    refreshSectionVisuals();
}

void RhythmStrip::setPendingElement(int elementId) {
    pendingElem_ = elementId;
    if (elementId >= 0) {
        blinkOn_ = true;
        if (blinkTimer_) blinkTimer_->start();
    } else {
        if (blinkTimer_) blinkTimer_->stop();
    }
    refreshSectionVisuals();
}

void RhythmStrip::applyBlinkTick() {
    blinkOn_ = !blinkOn_;
    refreshSectionVisuals();
}

void RhythmStrip::refreshSectionVisuals() {
    for (const SectionButton& sb : sectionButtons_) {
        QPushButton* b = sb.button;
        if (!b) continue;
        const bool hasData = korgMode_ ? elementAvail_.value(sb.elementId, true) : true;
        b->setEnabled(loaded_ && hasData);

        const bool isActive = (sb.elementId == activeElem_);
        const bool isPending = (sb.elementId == pendingElem_);
        forceLed(b, isActive || (isPending && blinkOn_));

        b->setProperty("pending", isPending);
        repolish(b);
    }
}

} // namespace prosound::ui
