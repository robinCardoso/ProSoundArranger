#include "ui/widgets/RhythmStrip.hpp"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QVariant>
#include <QVBoxLayout>

namespace prosound::ui {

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
            emit fillTriggered(i + 1);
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

    bottomLayout->addSpacing(14);
    syncStartButton_ = makeStripButton("SYNC START", "#ffb300", true);
    startStopButton_ = makeStripButton("START / STOP", "#66bb6a", true);

    connect(breakButton_, &QPushButton::toggled, this, [this](bool checked) {
        if (checked) {
            emit sectionLabelRequested("Seção: BREAK");
        }
    });
    connect(startStopButton_, &QPushButton::toggled, this, &RhythmStrip::playToggled);
}

} // namespace prosound::ui
