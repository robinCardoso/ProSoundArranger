#include "core/ArrangerCore.hpp"

#include <algorithm>

namespace prosound::core {

void ArrangerCore::play() {
    pushCommand(AudioCommand{CommandType::Play, 0, 0});
}

void ArrangerCore::stop() {
    pushCommand(AudioCommand{CommandType::Stop, 0, 0});
}

void ArrangerCore::setVariation(std::int32_t variationIndex) {
    const auto clamped = std::clamp(variationIndex, 0, 3);
    pushCommand(AudioCommand{CommandType::SetVariation, clamped, 0});
}

void ArrangerCore::triggerFill() {
    pushCommand(AudioCommand{CommandType::TriggerFill, 0, 0});
}

void ArrangerCore::setChord(std::int32_t rootNote, std::int32_t quality) {
    pushCommand(AudioCommand{CommandType::SetChord, rootNote, quality});
}

void ArrangerCore::setBpm(double bpm) {
    const double clamped = std::clamp(bpm, 30.0, 300.0);
    sharedState_.bpm.store(clamped, std::memory_order_relaxed);
}

void ArrangerCore::setMasterVolume(float volume) {
    const float clamped = std::clamp(volume, 0.0f, 1.0f);
    sharedState_.masterVolume.store(clamped, std::memory_order_relaxed);
}

void ArrangerCore::setTestToneEnabled(bool enabled) {
    sharedState_.testToneEnabled.store(enabled, std::memory_order_relaxed);
}

ChordResult ArrangerCore::handleMidiNoteOn(std::uint8_t note, std::uint8_t velocity) {
    chordRecognizer_.noteOn(note, velocity);
    const ChordResult res = chordRecognizer_.recognize();
    if (res.valid) {
        setChord(res.root, 0);
    }
    return res;
}

ChordResult ArrangerCore::handleMidiNoteOff(std::uint8_t note) {
    chordRecognizer_.noteOff(note);
    const ChordResult res = chordRecognizer_.recognize();
    if (res.valid) {
        setChord(res.root, 0);
    }
    return res;
}

void ArrangerCore::clearMidiNotes() {
    chordRecognizer_.clear();
}

ChordResult ArrangerCore::currentChord() const {
    return chordRecognizer_.recognize();
}

void ArrangerCore::pushCommand(const AudioCommand& cmd) {
    if (!commandQueue_.tryPush(cmd)) {
        sharedState_.droppedCommands.fetch_add(1, std::memory_order_relaxed);
    }
}

} // namespace prosound::core
