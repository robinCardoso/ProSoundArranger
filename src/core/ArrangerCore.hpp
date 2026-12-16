#pragma once

#include "core/AudioCommands.hpp"
#include "core/ChordRecognizer.hpp"
#include "core/SpscQueue.hpp"

namespace prosound::core {

/// High-level musical arranger core (non-RT control + shared lock-free bridge).
class ArrangerCore {
public:
    static constexpr std::size_t kCommandQueueCapacity = 256;
    using CommandQueue = SpscQueue<AudioCommand, kCommandQueueCapacity>;

    ArrangerCore() = default;

    // Control methods called from UI / non-RT thread
    void play();
    void stop();
    void setVariation(std::int32_t variationIndex);
    void triggerFill();
    void setChord(std::int32_t rootNote, std::int32_t quality);
    void setBpm(double bpm);
    void setMasterVolume(float volume);
    void setTestToneEnabled(bool enabled);

    // MIDI note & chord recognition (non-RT thread)
    ChordResult handleMidiNoteOn(std::uint8_t note, std::uint8_t velocity);
    ChordResult handleMidiNoteOff(std::uint8_t note);
    void clearMidiNotes();
    ChordResult currentChord() const;

    // Accessors for AudioEngine (RT callback consumes from commandQueue)
    CommandQueue& commandQueue() noexcept { return commandQueue_; }
    SharedAudioState& sharedState() noexcept { return sharedState_; }
    const SharedAudioState& sharedState() const noexcept { return sharedState_; }

private:
    void pushCommand(const AudioCommand& cmd);

    CommandQueue commandQueue_;
    SharedAudioState sharedState_;
    ChordRecognizer chordRecognizer_;
};

} // namespace prosound::core
