#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace prosound::core {

enum class MidiFileEventType : std::uint8_t {
    NoteOff = 0,
    NoteOn,
    ControlChange,
    ProgramChange,
    PitchBend
};

struct MidiFileEvent {
    double timeSeconds{0.0};
    MidiFileEventType type{MidiFileEventType::NoteOn};
    std::uint8_t channel{0};
    std::uint8_t data1{0};
    std::uint8_t data2{0};
    std::uint16_t pitch14{8192};
};

struct InitialChannelState {
    int program{-1};
    int msb{0};
    int lsb{0};
    int volume{100};
};

/// Standard MIDI File (.mid / .kar) parser and deterministic transport player.
/// Runs off the audio thread and dispatches channel events (0..15) via callback.
class MidiFilePlayer {
public:
    using EventCallback = std::function<void(const MidiFileEvent&)>;

    bool loadFile(const std::string& path);
    void unload();

    void play();
    void pause();
    void stop(const EventCallback& allNotesOffCb = nullptr);
    void seek(double seconds, const EventCallback& allNotesOffCb = nullptr);

    void advance(double deltaSeconds, const EventCallback& cb);
    void advanceFrames(std::uint64_t frameCount, std::uint32_t sampleRate, const EventCallback& cb);

    bool isLoaded() const;
    bool isPlaying() const;
    double currentTimeSeconds() const;
    double durationSeconds() const;
    int bpm() const;
    std::string lyricsText() const;
    std::size_t eventCount() const;
    std::array<InitialChannelState, 16> initialChannelStates() const;

private:
    mutable std::mutex mutex_;
    std::vector<MidiFileEvent> events_;
    std::size_t cursor_{0};
    double currentTime_{0.0};
    double duration_{0.0};
    int bpm_{120};
    bool playing_{false};
    std::string lyrics_;
};

} // namespace prosound::core
