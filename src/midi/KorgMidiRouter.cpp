#include "midi/KorgMidiRouter.hpp"
#include "core/ArrangerCore.hpp"
#include "core/MidiFilePlayer.hpp"
#include "midi/MidiOutputManager.hpp"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>
#include <iomanip>
#include <sstream>

namespace prosound::midi {

KorgMidiRouter::KorgMidiRouter(core::ArrangerCore& core,
                               MidiOutputManager* midiOut,
                               QObject* parent)
    : QObject(parent)
    , core_(core)
    , midiOut_(midiOut) {
}

void KorgMidiRouter::setCustomSink(MidiSink sink) {
    customSink_ = std::move(sink);
    hasCustomSink_ = true;
}

bool KorgMidiRouter::isVoiceAudible(int layer0To3) const {
    if (layer0To3 < 0 || layer0To3 >= 4) return false;
    bool anySolo = false;
    for (const auto& l : layers_) {
        if (l.soloed) { anySolo = true; break; }
    }
    const auto& l = layers_[static_cast<std::size_t>(layer0To3)];
    if (l.muted) return false;
    if (anySolo && !l.soloed) return false;
    return true;
}

int KorgMidiRouter::effectiveVoiceVolume(int layer0To3) const {
    if (!isVoiceAudible(layer0To3)) return 0;
    const int base = layers_[static_cast<std::size_t>(layer0To3)].volume;
    const int master = std::clamp(masterGainPermille_.load(std::memory_order_relaxed), 0, 1000);
    const int kbdBal = std::clamp(kbdBalanceGainPermille_.load(std::memory_order_relaxed), 0, 1000);
    const long long v = static_cast<long long>(base) * master * kbdBal;
    return static_cast<int>(std::clamp<long long>((v + 500000) / 1000000, 0, 127));
}

void KorgMidiRouter::setMasterGainPermille(int permille) {
    masterGainPermille_.store(std::clamp(permille, 0, 1000), std::memory_order_relaxed);
    applyLayerVolumes();
}

void KorgMidiRouter::setKeyboardBalanceGainPermille(int permille) {
    kbdBalanceGainPermille_.store(std::clamp(permille, 0, 1000), std::memory_order_relaxed);
    applyLayerVolumes();
}

int KorgMidiRouter::voiceVolume(int layer0To3) const noexcept {
    if (layer0To3 < 0 || layer0To3 >= 4) return 100;
    return layers_[static_cast<std::size_t>(layer0To3)].volume;
}

bool KorgMidiRouter::voiceMuted(int layer0To3) const noexcept {
    if (layer0To3 < 0 || layer0To3 >= 4) return false;
    return layers_[static_cast<std::size_t>(layer0To3)].muted;
}

bool KorgMidiRouter::voiceSoloed(int layer0To3) const noexcept {
    if (layer0To3 < 0 || layer0To3 >= 4) return false;
    return layers_[static_cast<std::size_t>(layer0To3)].soloed;
}

int KorgMidiRouter::voiceOctave(int layer0To3) const noexcept {
    if (layer0To3 < 0 || layer0To3 >= 4) return 0;
    return layers_[static_cast<std::size_t>(layer0To3)].octaveShift;
}

void KorgMidiRouter::setVoiceVolume(int layer0To3, int volume0To127) {
    if (layer0To3 < 0 || layer0To3 >= 4) return;
    layers_[static_cast<std::size_t>(layer0To3)].volume = std::clamp(volume0To127, 0, 127);
    applyLayerVolumes();
}

void KorgMidiRouter::setVoiceMute(int layer0To3, bool muted) {
    if (layer0To3 < 0 || layer0To3 >= 4) return;
    layers_[static_cast<std::size_t>(layer0To3)].muted = muted;
    applyLayerVolumes();
}

void KorgMidiRouter::setVoiceSolo(int layer0To3, bool soloed) {
    if (layer0To3 < 0 || layer0To3 >= 4) return;
    layers_[static_cast<std::size_t>(layer0To3)].soloed = soloed;
    applyLayerVolumes();
}

void KorgMidiRouter::setVoiceOctave(int layer0To3, int octaves) {
    if (layer0To3 < 0 || layer0To3 >= 4) return;
    layers_[static_cast<std::size_t>(layer0To3)].octaveShift = std::clamp(octaves, -3, 3);
}

void KorgMidiRouter::applyLayerVolumes() {
    for (int i = 0; i < 4; ++i) {
        const int eff = effectiveVoiceVolume(i);
        if (hasCustomSink_ && customSink_.controlChange) {
            customSink_.controlChange(i, 7, eff);
        } else if (midiOut_) {
            midiOut_->sendControlChange(i, 7, eff);
        }
    }
}

void KorgMidiRouter::sendVoiceProgram(int layer0To3, int msb, int lsb, int program) {
    if (layer0To3 < 0 || layer0To3 >= 4) return;
    sendBankAndProgram(layer0To3, msb, lsb, program);
}

void KorgMidiRouter::sendBankAndProgram(int channel0To15, int msb, int lsb, int program) {
    if (channel0To15 < 0 || channel0To15 >= 16) return;
    if (hasCustomSink_ && customSink_.bankAndProgram) {
        customSink_.bankAndProgram(channel0To15, msb, lsb, program);
    } else if (midiOut_) {
        midiOut_->sendBankAndProgram(channel0To15, msb, lsb, program);
    }
}

void KorgMidiRouter::setChannelKorgPresetOverride(int ch, int msb, int lsb, int program) {
    if (ch < 0 || ch >= 16) return;
    channelOverrides_[static_cast<std::size_t>(ch)] = ChannelPresetOverride{true, msb, lsb, program};
    sendBankAndProgram(ch, msb, lsb, program);
}

void KorgMidiRouter::clearChannelKorgPresetOverride(int ch) {
    if (ch < 0 || ch >= 16) return;
    channelOverrides_[static_cast<std::size_t>(ch)].active = false;
}

void KorgMidiRouter::clearAllChannelKorgPresetOverrides() {
    for (auto& ov : channelOverrides_) {
        ov.active = false;
    }
}

bool KorgMidiRouter::hasChannelKorgPresetOverride(int ch) const noexcept {
    if (ch < 0 || ch >= 16) return false;
    return channelOverrides_[static_cast<std::size_t>(ch)].active;
}

void KorgMidiRouter::dispatchMidiFileEvent(const core::MidiFileEvent& ev) {
    if (target_ != OutputTarget::ExternalKorgMidi) return;
    const int ch = static_cast<int>(ev.channel);
    if (ch < 0 || ch >= 16) return;

    switch (ev.type) {
        case core::MidiFileEventType::NoteOn:
            sendNoteOnOut(ch, ev.data1, ev.data2);
            break;
        case core::MidiFileEventType::NoteOff:
            sendNoteOffOut(ch, ev.data1);
            break;
        case core::MidiFileEventType::ControlChange:
            if (hasChannelKorgPresetOverride(ch) && (ev.data1 == 0 || ev.data1 == 32)) {
                return;
            }
            if (hasCustomSink_ && customSink_.controlChange) {
                customSink_.controlChange(ch, ev.data1, ev.data2);
            } else if (midiOut_) {
                midiOut_->sendControlChange(ch, ev.data1, ev.data2);
            }
            break;
        case core::MidiFileEventType::ProgramChange:
            if (hasChannelKorgPresetOverride(ch)) {
                return;
            }
            if (hasCustomSink_ && customSink_.programChange) {
                customSink_.programChange(ch, ev.data1);
            } else if (midiOut_) {
                midiOut_->sendProgramChange(ch, ev.data1);
            }
            break;
        case core::MidiFileEventType::PitchBend:
            if (hasCustomSink_ && customSink_.pitchBend) {
                customSink_.pitchBend(ch, ev.pitch14);
            } else if (midiOut_) {
                midiOut_->sendPitchBend(ch, ev.pitch14);
            }
            break;
    }
}

void KorgMidiRouter::panicActiveChannels() {
    for (int ch = 0; ch < 16; ++ch) {
        auto& notes = activeNotes_[static_cast<std::size_t>(ch)];
        for (int note : notes) {
            if (hasCustomSink_ && customSink_.noteOff) {
                customSink_.noteOff(ch, note);
            } else if (midiOut_) {
                midiOut_->sendNoteOff(ch, note);
            }
        }
        notes.clear();
        // Panic padrão: Reset All Controllers (CC 121) + All Notes Off (CC 123)
        // em TODOS os 16 canais (não só nos ativos).
        if (hasCustomSink_ && customSink_.controlChange) {
            customSink_.controlChange(ch, 121, 0);
            customSink_.controlChange(ch, 123, 0);
        } else if (midiOut_) {
            midiOut_->sendControlChange(ch, 121, 0);
            midiOut_->sendControlChange(ch, 123, 0);
        }
        activeChannels_[static_cast<std::size_t>(ch)] = false;
    }
}

void KorgMidiRouter::sendNoteOnOut(int ch, int note, int vel) {
    if (ch >= 0 && ch < 16) {
        activeChannels_[static_cast<std::size_t>(ch)] = true;
        auto& notes = activeNotes_[static_cast<std::size_t>(ch)];
        if (std::find(notes.begin(), notes.end(), note) == notes.end()) {
            notes.push_back(note);
        }
    }
    if (hasCustomSink_ && customSink_.noteOn) {
        customSink_.noteOn(ch, note, vel);
    } else if (midiOut_) {
        midiOut_->sendNoteOn(ch, note, vel);
    }
}

void KorgMidiRouter::sendNoteOffOut(int ch, int note) {
    if (ch >= 0 && ch < 16) {
        auto& notes = activeNotes_[static_cast<std::size_t>(ch)];
        notes.erase(std::remove(notes.begin(), notes.end(), note), notes.end());
    }
    if (hasCustomSink_ && customSink_.noteOff) {
        customSink_.noteOff(ch, note);
    } else if (midiOut_) {
        midiOut_->sendNoteOff(ch, note);
    }
}

void KorgMidiRouter::handleIncomingNoteOn(int note, int velocity) {
    if (note < splitPoint_) {
        core_.handleMidiNoteOn(static_cast<std::uint8_t>(note), static_cast<std::uint8_t>(velocity));
        if (target_ == OutputTarget::ExternalKorgMidi && isVoiceAudible(kChLow)) {
            const int shifted = std::clamp(note + layers_[kChLow].octaveShift * 12, 0, 127);
            sendNoteOnOut(kChLow, shifted, velocity);
        }
    } else {
        if (target_ == OutputTarget::ExternalKorgMidi) {
            for (int ch = kChUp1; ch <= kChUp3; ++ch) {
                if (isVoiceAudible(ch)) {
                    const int shifted = std::clamp(note + layers_[static_cast<std::size_t>(ch)].octaveShift * 12, 0, 127);
                    sendNoteOnOut(ch, shifted, velocity);
                }
            }
        }
    }
}

void KorgMidiRouter::handleIncomingNoteOff(int note) {
    if (note < splitPoint_) {
        core_.handleMidiNoteOff(static_cast<std::uint8_t>(note));
        if (target_ == OutputTarget::ExternalKorgMidi) {
            const int shifted = std::clamp(note + layers_[kChLow].octaveShift * 12, 0, 127);
            sendNoteOffOut(kChLow, shifted);
        }
    } else {
        if (target_ == OutputTarget::ExternalKorgMidi) {
            for (int ch = kChUp1; ch <= kChUp3; ++ch) {
                const int shifted = std::clamp(note + layers_[static_cast<std::size_t>(ch)].octaveShift * 12, 0, 127);
                sendNoteOffOut(ch, shifted);
            }
        }
    }
}

void KorgMidiRouter::handleIncomingControlChange(int cc, int value) {
    if (cc == 0) {
        lastReceived_.msb = value & 0x7F;
        lastReceived_.hasReceived = true;
    } else if (cc == 32) {
        lastReceived_.lsb = value & 0x7F;
        lastReceived_.hasReceived = true;
    }
    if (target_ != OutputTarget::ExternalKorgMidi) return;
    for (int ch = 0; ch < 4; ++ch) {
        if (isVoiceAudible(ch) || cc == 64) { // always forward sustain-off/on
            if (hasCustomSink_ && customSink_.controlChange) {
                customSink_.controlChange(ch, cc, value);
            } else if (midiOut_) {
                midiOut_->sendControlChange(ch, cc, value);
            }
        }
    }
}

void KorgMidiRouter::handleIncomingProgramChange(int program) {
    lastReceived_.program = program & 0x7F;
    lastReceived_.hasReceived = true;
}

void KorgMidiRouter::handleIncomingPitchBend(int value14Bit) {
    if (target_ != OutputTarget::ExternalKorgMidi) return;
    for (int ch = 0; ch < 4; ++ch) {
        if (isVoiceAudible(ch)) {
            if (hasCustomSink_ && customSink_.pitchBend) {
                customSink_.pitchBend(ch, value14Bit);
            } else if (midiOut_) {
                midiOut_->sendPitchBend(ch, value14Bit);
            }
        }
    }
}

std::string KorgMidiRouter::toHexString(const QByteArray& data) {
    std::ostringstream oss;
    for (int i = 0; i < data.size(); ++i) {
        if (i > 0) oss << ' ';
        oss << std::uppercase << std::hex << std::setw(2) << std::setfill('0')
            << (static_cast<unsigned int>(static_cast<unsigned char>(data[i])));
    }
    return oss.str();
}

void KorgMidiRouter::setPersistencePath(const std::string& jsonPath) {
    persistencePath_ = jsonPath;
}

void KorgMidiRouter::setMapping(const std::string& actionId, const std::string& hexPattern) {
    if (actionId.empty() || hexPattern.empty()) return;
    for (auto& m : mappings_) {
        if (m.actionId == actionId) {
            m.hexPattern = hexPattern;
            saveMappings();
            return;
        }
    }
    mappings_.push_back(SysExActionMapping{actionId, hexPattern});
    saveMappings();
}

void KorgMidiRouter::removeMapping(const std::string& actionId) {
    const auto oldSize = mappings_.size();
    mappings_.erase(
        std::remove_if(mappings_.begin(), mappings_.end(), [&actionId](const SysExActionMapping& m) {
            return m.actionId == actionId;
        }),
        mappings_.end());
    if (mappings_.size() != oldSize) {
        saveMappings();
    }
}

std::string KorgMidiRouter::matchSysEx(const QByteArray& data) const {
    const std::string hex = toHexString(data);
    for (const auto& m : mappings_) {
        if (m.hexPattern == hex) {
            return m.actionId;
        }
    }
    return {};
}

bool KorgMidiRouter::saveMappings() const {
    if (persistencePath_.empty()) return false;
    QJsonArray arr;
    for (const auto& m : mappings_) {
        QJsonObject obj;
        obj["actionId"] = QString::fromStdString(m.actionId);
        obj["hexPattern"] = QString::fromStdString(m.hexPattern);
        const char* statusStr = (m.trustStatus == MappingTrustStatus::Verified) ? "Verified"
                              : (m.trustStatus == MappingTrustStatus::Deprecated) ? "Deprecated"
                                                                                  : "Draft";
        obj["trustStatus"] = QString::fromLatin1(statusStr);
        arr.append(obj);
    }
    QJsonObject root;
    root["sysexMappings"] = arr;

    QSaveFile file(QString::fromStdString(persistencePath_));
    if (!file.open(QIODevice::WriteOnly)) return false;
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return file.commit();
}

bool KorgMidiRouter::loadMappings() {
    if (persistencePath_.empty()) return false;
    QFile file(QString::fromStdString(persistencePath_));
    if (!file.open(QIODevice::ReadOnly)) return false;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) return false;

    std::vector<SysExActionMapping> loaded;
    for (const auto& v : doc.object()["sysexMappings"].toArray()) {
        if (!v.isObject()) continue;
        const QJsonObject obj = v.toObject();
        const std::string act = obj["actionId"].toString().toStdString();
        const std::string hex = obj["hexPattern"].toString().toStdString();
        if (!act.empty() && !hex.empty()) {
            const QString statusStr = obj["trustStatus"].toString();
            MappingTrustStatus status = MappingTrustStatus::Draft;
            if (statusStr == QStringLiteral("Verified")) {
                status = MappingTrustStatus::Verified;
            } else if (statusStr == QStringLiteral("Deprecated")) {
                status = MappingTrustStatus::Deprecated;
            }
            loaded.push_back(SysExActionMapping{act, hex, status});
        }
    }
    mappings_ = std::move(loaded);
    return true;
}

} // namespace prosound::midi
