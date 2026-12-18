#pragma once

#include "MidiSecurityTypes.hpp"

#include <QByteArray>
#include <QObject>
#include <array>
#include <atomic>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace prosound::core {
class ArrangerCore;
struct MidiFileEvent;
}

namespace prosound::midi {

class MidiOutputManager;

enum class OutputTarget {
    InternalSF2 = 0,
    ExternalKorgMidi
};

struct VoiceLayerState {
    bool muted{false};
    bool soloed{false};
    int volume{100};
    int octaveShift{0};
};

struct SysExActionMapping {
    std::string actionId;
    std::string hexPattern;
    MappingTrustStatus trustStatus = MappingTrustStatus::Draft;
};

/// Routes live keyboard MIDI input (Local Control Off) to either Internal SF2
/// or External Korg Pa700/Pa4X MIDI Out channels (UP1=0, UP2=1, UP3=2, LOW=3),
/// handles Split, Voice Mixer (Volume/Mute/Solo), and SysEx Learn mappings.
class KorgMidiRouter : public QObject {
    Q_OBJECT

public:
    static constexpr int kChUp1 = 0;
    static constexpr int kChUp2 = 1;
    static constexpr int kChUp3 = 2;
    static constexpr int kChLow = 3;
    static constexpr int kChStyleStart = 8;
    static constexpr int kChDrum = 9;
    static constexpr int kChStyleEnd = 15;

    struct MidiSink {
        std::function<void(int ch, int note, int vel)> noteOn;
        std::function<void(int ch, int note)> noteOff;
        std::function<void(int ch, int cc, int val)> controlChange;
        std::function<void(int ch, int prog)> programChange;
        std::function<void(int ch, int val14)> pitchBend;
        std::function<void(int ch, int msb, int lsb, int prog)> bankAndProgram;
    };

    explicit KorgMidiRouter(core::ArrangerCore& core,
                            MidiOutputManager* midiOut = nullptr,
                            QObject* parent = nullptr);

    void setCustomSink(MidiSink sink);

    void setOutputTarget(OutputTarget target) noexcept { target_ = target; }
    OutputTarget outputTarget() const noexcept { return target_; }

    void setSplitPoint(int midiNote) noexcept { splitPoint_ = midiNote; }
    int splitPoint() const noexcept { return splitPoint_; }

    void setVoiceVolume(int layer0To3, int volume0To127);
    void setMasterGainPermille(int permille);
    void setKeyboardBalanceGainPermille(int permille);
    int voiceVolume(int layer0To3) const noexcept;
    bool voiceMuted(int layer0To3) const noexcept;
    bool voiceSoloed(int layer0To3) const noexcept;
    int voiceOctave(int layer0To3) const noexcept;
    void setVoiceMute(int layer0To3, bool muted);
    void setVoiceSolo(int layer0To3, bool soloed);
    void setVoiceOctave(int layer0To3, int octaves);
    void sendVoiceProgram(int layer0To3, int msb, int lsb, int program);
    void sendBankAndProgram(int channel0To15, int msb, int lsb, int program);
    void setChannelKorgPresetOverride(int ch, int msb, int lsb, int program);
    void clearChannelKorgPresetOverride(int ch);
    void clearAllChannelKorgPresetOverrides();
    bool hasChannelKorgPresetOverride(int ch) const noexcept;
    void dispatchMidiFileEvent(const core::MidiFileEvent& ev);
    void panicActiveChannels();
    int effectiveVoiceVolume(int layer0To3) const;
    bool isVoiceAudible(int layer0To3) const;

    void handleIncomingNoteOn(int note, int velocity);
    void handleIncomingNoteOff(int note);
    void handleIncomingControlChange(int cc, int value);
    void handleIncomingProgramChange(int program);
    void handleIncomingPitchBend(int value14Bit);

    struct ReceivedBankProgram {
        int msb{121};
        int lsb{0};
        int program{0};
        bool hasReceived{false};
    };
    ReceivedBankProgram lastReceivedBankAndProgram() const noexcept { return lastReceived_; }

    // SysEx Learn & Persistence
    void setPersistencePath(const std::string& jsonPath);
    bool saveMappings() const;
    bool loadMappings();
    void setMapping(const std::string& actionId, const std::string& hexPattern);
    void removeMapping(const std::string& actionId);
    std::string matchSysEx(const QByteArray& data) const;
    static std::string toHexString(const QByteArray& data);
    const std::vector<SysExActionMapping>& mappings() const noexcept { return mappings_; }

signals:
    void sysExActionTriggered(const QString& actionId);

private:
    void applyLayerVolumes();
    void sendNoteOnOut(int ch, int note, int vel);
    void sendNoteOffOut(int ch, int note);

    core::ArrangerCore& core_;
    MidiOutputManager* midiOut_{nullptr};
    MidiSink customSink_{};
    bool hasCustomSink_{false};

    OutputTarget target_{OutputTarget::InternalSF2};
    struct ChannelPresetOverride {
        bool active{false};
        int msb{121};
        int lsb{0};
        int program{0};
    };
    std::array<ChannelPresetOverride, 16> channelOverrides_{};
    ReceivedBankProgram lastReceived_{};
    int splitPoint_{60}; // C3
    std::array<VoiceLayerState, 4> layers_{};
    std::atomic<int> masterGainPermille_{1000};
    std::atomic<int> kbdBalanceGainPermille_{1000};
    std::string persistencePath_;
    std::array<bool, 16> activeChannels_{};
    std::array<std::vector<int>, 16> activeNotes_;
    std::vector<SysExActionMapping> mappings_;
};

} // namespace prosound::midi
