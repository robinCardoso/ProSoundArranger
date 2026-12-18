#include "ui/widgets/MixerPanel.hpp"
#include "ui/widgets/ChannelStrip.hpp"

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QList>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <array>
#include <utility>

namespace prosound::ui {

MixerPanel::MixerPanel(QWidget* parent) : QWidget(parent) {
    auto* mixersCol = new QVBoxLayout(this);
    mixersCol->setContentsMargins(0, 0, 0, 0);
    mixersCol->setSpacing(8);

    // Part 1: MIXER 24 (4 pages of 6 horizontal faders)
    auto* mixer24Box = new QFrame(this);
    mixer24Box->setObjectName("panelCard");
    auto* m24Layout = new QVBoxLayout(mixer24Box);
    m24Layout->setContentsMargins(10, 8, 14, 10);
    m24Layout->setSpacing(4);

    auto* m24HeaderTop = new QHBoxLayout();
    auto* m24Title = new QLabel("MIXER 24", mixer24Box);
    m24Title->setFixedWidth(92);
    m24Title->setObjectName("mixer24Title");
    m24HeaderTop->addWidget(m24Title);

    auto* midiBtn = new QPushButton("MIDI", mixer24Box);
    midiBtn->setCheckable(true);
    midiBtn->setObjectName("midiModeBtn");
    m24HeaderTop->addWidget(midiBtn);

    m24HeaderTop->addStretch(1);

    auto* m24ResetBtn = new QPushButton("RST M/S", mixer24Box);
    m24ResetBtn->setObjectName("mixerResetBtn");
    m24HeaderTop->addWidget(m24ResetBtn);

    modeStack_ = new QStackedWidget(mixer24Box);
    auto* m24Container = new QWidget(modeStack_);
    auto* m24ContainerLayout = new QVBoxLayout(m24Container);
    m24ContainerLayout->setContentsMargins(0, 0, 0, 0);
    m24ContainerLayout->setSpacing(4);

    auto* m24HeaderPages = new QHBoxLayout();
    m24HeaderPages->setSpacing(4);
    auto* m24Strips = new QList<ChannelStrip*>();

    auto* pageGroup = new QButtonGroup(this);
    pageGroup->setExclusive(true);
    mixerPages_ = new QStackedWidget(m24Container);
    const std::array<QString, 4> pageTitles = {"1–6", "7–12", "13–18", "19–24"};
    const std::array<QString, 6> defaultInsts = {"Kick", "Snare", "HiHat", "Perc", "Bass", "Guitar"};

    for (int p = 0; p < 4; ++p) {
        mixerPageButtons_[p] = new QPushButton(pageTitles[p], mixer24Box);
        mixerPageButtons_[p]->setCheckable(true);
        mixerPageButtons_[p]->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        mixerPageButtons_[p]->setObjectName("mixerPageBtn");
        pageGroup->addButton(mixerPageButtons_[p], p);
        m24HeaderPages->addWidget(mixerPageButtons_[p]);

        auto* pageWidget = new QWidget(mixerPages_);
        auto* pageRows = new QVBoxLayout(pageWidget);
        pageRows->setContentsMargins(0, 0, 0, 6);
        pageRows->setSpacing(2);
        const int startCh = p * 6 + 1;
        const int endCh = startCh + 5;
        for (int chNum = startCh; chNum <= endCh; ++chNum) {
            auto* strip = new ChannelStrip(QString("CH %1").arg(chNum), defaultInsts[(chNum - 1) % 6], "#90caf9", true, pageWidget);
            m24Strips->append(strip);
            pageRows->addWidget(strip);
        }
        mixerPages_->addWidget(pageWidget);
        connect(mixerPageButtons_[p], &QPushButton::clicked, this, [this, p]() {
            mixerPages_->setCurrentIndex(p);
        });
    }
    connect(m24ResetBtn, &QPushButton::clicked, this, [m24Strips]() {
        for (auto* s : *m24Strips) {
            s->resetMuteSolo();
        }
    });
    mixerPageButtons_[0]->setChecked(true);
    m24Layout->addLayout(m24HeaderTop);
    m24ContainerLayout->addLayout(m24HeaderPages);
    m24ContainerLayout->addWidget(mixerPages_, 1);
    modeStack_->addWidget(m24Container);

    // Page 1 of modeStack_: MIXER MIDI (16 channels: CH 1-8, CH 9-16)
    auto* mMidiContainer = new QWidget(modeStack_);
    auto* mMidiLayout = new QVBoxLayout(mMidiContainer);
    mMidiLayout->setContentsMargins(0, 0, 0, 0);
    mMidiLayout->setSpacing(4);

    auto* midiHeaderPages = new QHBoxLayout();
    midiHeaderPages->setSpacing(4);
    auto* midiPageGroup = new QButtonGroup(this);
    midiPageGroup->setExclusive(true);
    midiPages_ = new QStackedWidget(mMidiContainer);
    const std::array<QString, 2> midiLabels = {"CH 1–8", "CH 9–16"};
    for (int p = 0; p < 2; ++p) {
        midiPageButtons_[p] = new QPushButton(midiLabels[p], mMidiContainer);
        midiPageButtons_[p]->setCheckable(true);
        midiPageButtons_[p]->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        midiPageButtons_[p]->setObjectName("midiPageBtn");
        midiPageGroup->addButton(midiPageButtons_[p]);
        midiHeaderPages->addWidget(midiPageButtons_[p]);

        auto* pageWidget = new QWidget(midiPages_);
        auto* pageRows = new QVBoxLayout(pageWidget);
        pageRows->setContentsMargins(0, 0, 0, 4);
        pageRows->setSpacing(2);
        const int startCh = p * 8 + 1;
        const int endCh = startCh + 7;
        for (int chNum = startCh; chNum <= endCh; ++chNum) {
            const QString inst = (chNum == 10) ? "Drums" : QString("MIDI %1").arg(chNum);
            auto* strip = new ChannelStrip(QString("CH %1").arg(chNum), inst, "#4fc3f7", true, pageWidget);
            if (chNum >= 1 && chNum <= 16) {
                const int chIdx = chNum - 1;
                midiStrips_[static_cast<std::size_t>(chIdx)] = strip;
                connect(strip, &ChannelStrip::volumeChanged, this, [this, chIdx](int v) {
                    emit midiChannelVolumeChanged(chIdx, v);
                });
                connect(strip, &ChannelStrip::muteToggled, this, [this, chIdx](bool m) {
                    emit midiChannelMuteToggled(chIdx, m);
                });
                connect(strip, &ChannelStrip::soloToggled, this, [this, chIdx](bool s) {
                    emit midiChannelSoloToggled(chIdx, s);
                });
                connect(strip, &ChannelStrip::presetPickRequested, this, [this, chIdx]() {
                    emit midiChannelPresetRequested(chIdx);
                });
                connect(strip, &ChannelStrip::focusRequested, this, [this, chIdx]() {
                    emit midiChannelFocused(chIdx);
                });
            }
            m24Strips->append(strip);
            pageRows->addWidget(strip);
        }
        midiPages_->addWidget(pageWidget);
        connect(midiPageButtons_[p], &QPushButton::clicked, this, [this, p]() {
            midiPages_->setCurrentIndex(p);
        });
    }
    midiPageButtons_[0]->setChecked(true);
    mMidiLayout->addLayout(midiHeaderPages);
    mMidiLayout->addWidget(midiPages_, 1);
    modeStack_->addWidget(mMidiContainer);

    m24Layout->addWidget(modeStack_, 1);

    connect(midiBtn, &QPushButton::toggled, this, [this, m24Title](bool checked) {
        modeStack_->setCurrentIndex(checked ? 1 : 0);
        m24Title->setText(checked ? "MIXER MIDI 16" : "MIXER 24");
        if (checked) {
            emit midiPlayerRequested();
        }
    });
    mixersCol->addWidget(mixer24Box, 7);

    // Part 2: MIXER VOICE (SET 1-4 + UP1, UP2, UP3, LOW)
    auto* voiceBox = new QFrame(this);
    voiceBox->setObjectName("panelCard");
    auto* voiceLayout = new QVBoxLayout(voiceBox);
    voiceLayout->setContentsMargins(10, 8, 14, 10);
    voiceLayout->setSpacing(6);

    auto* voiceHeader = new QHBoxLayout();
    auto* voiceTitle = new QLabel("MIXER VOICE", voiceBox);
    voiceTitle->setObjectName("mixerVoiceTitle");
    voiceHeader->addWidget(voiceTitle);
    auto* setGroup = new QButtonGroup(voiceBox);
    setGroup->setExclusive(true);
    for (int s = 0; s < 4; ++s) {
        auto* setBtn = new QPushButton(QString("SET %1").arg(s + 1), voiceBox);
        setBtn->setCheckable(true);
        setBtn->setChecked(s == 0);
        setBtn->setObjectName("voiceSetBtn");
        setGroup->addButton(setBtn, s);
        voiceHeader->addWidget(setBtn);
    }
    auto* voiceResetBtn = new QPushButton("RST M/S", voiceBox);
    voiceResetBtn->setObjectName("voiceResetBtn");
    voiceHeader->addWidget(voiceResetBtn);
    voiceLayout->addLayout(voiceHeader);

    auto* voiceStrips = new QList<ChannelStrip*>();
    const std::array<std::pair<QString, QString>, 4> voiceParts = {{
        {"UP 1", "PadPiano"},
        {"UP 2", "Dark Pad"},
        {"UP 3", "Real Strings"},
        {"LOW", "Movie Strings"}
    }};
    for (int layer = 0; layer < 4; ++layer) {
        const auto& [part, inst] = voiceParts[static_cast<std::size_t>(layer)];
        auto* strip = new ChannelStrip(part, inst, "#69f0ae", true, voiceBox);
        voiceStrips_[static_cast<std::size_t>(layer)] = strip;
        voiceStrips->append(strip);
        voiceLayout->addWidget(strip);
        connect(strip, &ChannelStrip::volumeChanged, this, [this, layer](int v) {
            emit voiceVolumeChanged(layer, v);
        });
        connect(strip, &ChannelStrip::muteToggled, this, [this, layer](bool m) {
            emit voiceMuteToggled(layer, m);
        });
        connect(strip, &ChannelStrip::soloToggled, this, [this, layer](bool s) {
            emit voiceSoloToggled(layer, s);
        });
        connect(strip, &ChannelStrip::presetPickRequested, this, [this, layer]() {
            emit voicePresetRequested(layer);
        });
    }
    connect(voiceResetBtn, &QPushButton::clicked, this, [voiceStrips]() {
        for (auto* s : *voiceStrips) {
            s->resetMuteSolo();
        }
    });
    mixersCol->addWidget(voiceBox, 4);
}

void MixerPanel::setMidiChannelInstrument(int ch, const QString& name) {
    if (ch >= 0 && ch < 16 && midiStrips_[static_cast<std::size_t>(ch)]) {
        midiStrips_[static_cast<std::size_t>(ch)]->setInstrumentName(name);
    }
}

void MixerPanel::setMidiChannelActivity(int ch, int level) {
    if (ch >= 0 && ch < 16 && midiStrips_[static_cast<std::size_t>(ch)]) {
        midiStrips_[static_cast<std::size_t>(ch)]->setMeterLevel(level);
    }
}

void MixerPanel::setMidiChannelVolume(int ch, int value0To127) {
    if (ch >= 0 && ch < 16 && midiStrips_[static_cast<std::size_t>(ch)]) {
        midiStrips_[static_cast<std::size_t>(ch)]->setVolume(value0To127);
    }
}

int MixerPanel::midiChannelVolume(int ch) const {
    if (ch >= 0 && ch < 16 && midiStrips_[static_cast<std::size_t>(ch)]) {
        return midiStrips_[static_cast<std::size_t>(ch)]->volume();
    }
    return 100;
}

void MixerPanel::nudgeMidiChannelVolume(int ch, int value0To127) {
    if (ch < 0 || ch >= 16 || !midiStrips_[static_cast<std::size_t>(ch)]) return;
    const int v = std::clamp(value0To127, 0, 127);
    midiStrips_[static_cast<std::size_t>(ch)]->setVolume(v); // bloqueia signals do fader
    emit midiChannelVolumeChanged(ch, v);                    // mesmo caminho do usuario
}

QSlider* MixerPanel::midiChannelFader(int ch) const {
    if (ch < 0 || ch >= 16 || !midiStrips_[static_cast<std::size_t>(ch)]) return nullptr;
    return midiStrips_[static_cast<std::size_t>(ch)]->fader();
}

void MixerPanel::setMidiChannelMute(int ch, bool muted) {
    if (ch >= 0 && ch < 16 && midiStrips_[static_cast<std::size_t>(ch)]) {
        midiStrips_[static_cast<std::size_t>(ch)]->setMuted(muted);
    }
}

void MixerPanel::setMidiChannelSolo(int ch, bool soloed) {
    if (ch >= 0 && ch < 16 && midiStrips_[static_cast<std::size_t>(ch)]) {
        midiStrips_[static_cast<std::size_t>(ch)]->setSoloed(soloed);
    }
}

void MixerPanel::setVoiceInstrument(int layer0To3, const QString& name) {
    if (layer0To3 >= 0 && layer0To3 < 4 && voiceStrips_[static_cast<std::size_t>(layer0To3)]) {
        voiceStrips_[static_cast<std::size_t>(layer0To3)]->setInstrumentName(name);
    }
}

void MixerPanel::setVoiceVolume(int layer0To3, int value0To127) {
    if (layer0To3 >= 0 && layer0To3 < 4 && voiceStrips_[static_cast<std::size_t>(layer0To3)]) {
        voiceStrips_[static_cast<std::size_t>(layer0To3)]->setVolume(value0To127);
    }
}

void MixerPanel::setVoiceMute(int layer0To3, bool muted) {
    if (layer0To3 >= 0 && layer0To3 < 4 && voiceStrips_[static_cast<std::size_t>(layer0To3)]) {
        voiceStrips_[static_cast<std::size_t>(layer0To3)]->setMuted(muted);
    }
}

void MixerPanel::setVoiceSolo(int layer0To3, bool soloed) {
    if (layer0To3 >= 0 && layer0To3 < 4 && voiceStrips_[static_cast<std::size_t>(layer0To3)]) {
        voiceStrips_[static_cast<std::size_t>(layer0To3)]->setSoloed(soloed);
    }
}

} // namespace prosound::ui
