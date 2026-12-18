#pragma once

#include <QWidget>
#include <array>

class QPushButton;
class QSlider;
class QStackedWidget;

namespace prosound::ui {

class ChannelStrip;

class MixerPanel : public QWidget {
    Q_OBJECT

public:
    explicit MixerPanel(QWidget* parent = nullptr);
    void setMidiChannelInstrument(int ch, const QString& name);
    void setMidiChannelActivity(int ch, int level);
    void setMidiChannelVolume(int ch, int value0To127);
    int midiChannelVolume(int ch) const;
    void setMidiChannelMute(int ch, bool muted);
    void setMidiChannelSolo(int ch, bool soloed);
    void nudgeMidiChannelVolume(int ch, int value0To127); ///< seta fader e emite midiChannelVolumeChanged
    QSlider* midiChannelFader(int ch) const;
    void setVoiceInstrument(int layer0To3, const QString& name);
    void setVoiceVolume(int layer0To3, int value0To127);
    void setVoiceMute(int layer0To3, bool muted);
    void setVoiceSolo(int layer0To3, bool soloed);

signals:
    void midiPlayerRequested();
    void midiChannelVolumeChanged(int ch, int value0To127);
    void midiChannelMuteToggled(int ch, bool muted);
    void midiChannelSoloToggled(int ch, bool soloed);
    void voiceVolumeChanged(int layer0To3, int value0To127);
    void voiceMuteToggled(int layer0To3, bool muted);
    void voiceSoloToggled(int layer0To3, bool soloed);
    void midiChannelPresetRequested(int ch);
    void midiChannelFocused(int ch); ///< fader do canal tocado (alvo do VALUE)
    void voicePresetRequested(int layer0To3);

private:
    QStackedWidget* modeStack_{nullptr};
    QStackedWidget* mixerPages_{nullptr};
    std::array<QPushButton*, 4> mixerPageButtons_{};
    QStackedWidget* midiPages_{nullptr};
    std::array<QPushButton*, 2> midiPageButtons_{};
    std::array<ChannelStrip*, 16> midiStrips_{};
    std::array<ChannelStrip*, 4> voiceStrips_{};
};

} // namespace prosound::ui
