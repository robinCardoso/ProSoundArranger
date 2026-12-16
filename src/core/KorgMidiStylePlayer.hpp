#pragma once

#include "core/KorgStyleModel.hpp"
#include "midi/MidiSecurityTypes.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>

namespace prosound::core {

/// Motor de clock e reprodução de ritmos KORG via MIDI Out puro (sem áudio local).
/// Usa thread dedicada de alta resolução (std::thread + steady_clock), fora da thread da UI.
class KorgMidiStylePlayer {
public:
    using MidiEventSender = std::function<void(int channel, std::uint8_t status,
                                               std::uint8_t data1, std::uint8_t data2,
                                               midi::MappingTrustStatus trustStatus)>;
    using PanicCallback = std::function<void()>;

    KorgMidiStylePlayer(MidiEventSender sender, PanicCallback panicCb);
    ~KorgMidiStylePlayer();

    void setDocument(const KorgStyleDocument& doc, midi::MappingTrustStatus trustStatus);
    void setBpm(int bpm) noexcept;
    int bpm() const noexcept { return bpm_.load(std::memory_order_relaxed); }

    void setChordRootSemitones(int root0To11) noexcept;
    void requestElement(KorgStyleElementId elem) noexcept;
    KorgStyleElementId activeElement() const noexcept;

    void start();
    void stop();
    bool isPlaying() const noexcept { return playing_.load(std::memory_order_relaxed); }

    int currentBar() const noexcept { return currentBar_.load(std::memory_order_relaxed); }
    int totalBars() const noexcept { return totalBars_.load(std::memory_order_relaxed); }
    int currentBeat() const noexcept { return currentBeat_.load(std::memory_order_relaxed); }
    int beatsPerBar() const noexcept { return beatsPerBar_.load(std::memory_order_relaxed); }

    /// Regra fixa: Drum / Percussion nunca transpõem; apenas Bass / Acc seguem o acorde.
    static int transposeNoteForTrack(int note, bool isDrumOrPerc, int chordRootSemitones) noexcept;

private:
    void runLoop();

    MidiEventSender sender_;
    PanicCallback panicCb_;

    std::mutex docMutex_;
    KorgStyleDocument doc_;
    midi::MappingTrustStatus trustStatus_{midi::MappingTrustStatus::Draft};

    std::atomic<bool> playing_{false};
    std::atomic<int> bpm_{120};
    std::atomic<int> chordRootSemitones_{0};
    std::atomic<int> activeElement_{static_cast<int>(KorgStyleElementId::Var1)};
    std::atomic<int> pendingElement_{-1};
    std::atomic<int> currentBar_{1};
    std::atomic<int> totalBars_{1};
    std::atomic<int> currentBeat_{1};
    std::atomic<int> beatsPerBar_{4};

    std::thread worker_;
};

} // namespace prosound::core
