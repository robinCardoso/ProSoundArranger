#include "KorgMidiStylePlayer.hpp"

#include <algorithm>
#include <chrono>

namespace prosound::core {

KorgMidiStylePlayer::KorgMidiStylePlayer(MidiEventSender sender, PanicCallback panicCb)
    : sender_(std::move(sender))
    , panicCb_(std::move(panicCb)) {}

KorgMidiStylePlayer::~KorgMidiStylePlayer() {
    stop();
}

void KorgMidiStylePlayer::setDocument(const KorgStyleDocument& doc, midi::MappingTrustStatus trustStatus) {
    const bool wasPlaying = isPlaying();
    if (wasPlaying) {
        stop();
    }
    {
        std::lock_guard<std::mutex> lock(docMutex_);
        doc_ = doc;
        trustStatus_ = trustStatus;
        if (doc_.tempoBpm > 0) {
            bpm_.store(doc_.tempoBpm, std::memory_order_relaxed);
        }
        const int num = std::max(1, doc_.numerator);
        beatsPerBar_.store(num, std::memory_order_relaxed);
        const int ticksPerBar = kKorgPpqn * num;
        totalBars_.store(std::max(1, doc_.lengthTicks / std::max(1, ticksPerBar)), std::memory_order_relaxed);
    }
    if (wasPlaying) {
        start();
    }
}

void KorgMidiStylePlayer::setBpm(int bpm) noexcept {
    bpm_.store(std::clamp(bpm, 30, 300), std::memory_order_relaxed);
}

void KorgMidiStylePlayer::setChordRootSemitones(int root0To11) noexcept {
    const int norm = ((root0To11 % 12) + 12) % 12;
    chordRootSemitones_.store(norm, std::memory_order_relaxed);
}

void KorgMidiStylePlayer::requestElement(KorgStyleElementId elem) noexcept {
    pendingElement_.store(static_cast<int>(elem), std::memory_order_relaxed);
}

KorgStyleElementId KorgMidiStylePlayer::activeElement() const noexcept {
    return static_cast<KorgStyleElementId>(activeElement_.load(std::memory_order_relaxed));
}

int KorgMidiStylePlayer::transposeNoteForTrack(int note, bool isDrumOrPerc, int chordRootSemitones) noexcept {
    if (isDrumOrPerc) {
        return std::clamp(note, 0, 127);
    }
    return std::clamp(note + chordRootSemitones, 0, 127);
}

void KorgMidiStylePlayer::start() {
    if (playing_.exchange(true)) {
        return;
    }
    worker_ = std::thread(&KorgMidiStylePlayer::runLoop, this);
}

void KorgMidiStylePlayer::stop() {
    if (!playing_.exchange(false)) {
        return;
    }
    if (worker_.joinable()) {
        worker_.join();
    }
    if (panicCb_) {
        panicCb_();
    }
}

void KorgMidiStylePlayer::runLoop() {
    KorgStyleDocument localDoc;
    midi::MappingTrustStatus localTrust = midi::MappingTrustStatus::Draft;
    {
        std::lock_guard<std::mutex> lock(docMutex_);
        localDoc = doc_;
        localTrust = trustStatus_;
    }

    const int lengthTicks = std::max(1, localDoc.lengthTicks);
    int currentTick = 0;
    auto lastTime = std::chrono::steady_clock::now();

    while (playing_.load(std::memory_order_relaxed)) {
        const auto now = std::chrono::steady_clock::now();
        const double elapsedUs = std::chrono::duration<double, std::micro>(now - lastTime).count();
        const int curBpm = std::max(30, bpm_.load(std::memory_order_relaxed));
        const double usPerTick = (60.0 * 1'000'000.0) / (static_cast<double>(curBpm) * static_cast<double>(kKorgPpqn));

        if (elapsedUs >= usPerTick) {
            const int ticksToAdvance = static_cast<int>(elapsedUs / usPerTick);
            lastTime += std::chrono::microseconds(static_cast<long long>(ticksToAdvance * usPerTick));

            const int prevTick = currentTick;
            currentTick += ticksToAdvance;

            const int root = chordRootSemitones_.load(std::memory_order_relaxed);
            for (const auto& track : localDoc.tracks) {
                for (const auto& ev : track.events) {
                    const int t = static_cast<int>(ev.tick);
                    if (t >= prevTick && t < currentTick && sender_) {
                        std::uint8_t d1 = ev.data1;
                        if (ev.status == 0x90 || ev.status == 0x80) {
                            d1 = static_cast<std::uint8_t>(
                                transposeNoteForTrack(ev.data1, track.isDrumOrPerc, root));
                        }
                        sender_(track.midiChannel, ev.status, d1, ev.data2, localTrust);
                    }
                }
            }

            if (currentTick >= lengthTicks) {
                currentTick %= lengthTicks;
                const int pend = pendingElement_.exchange(-1, std::memory_order_relaxed);
                if (pend >= 0) {
                    activeElement_.store(pend, std::memory_order_relaxed);
                }
            }
            const int num = std::max(1, localDoc.numerator);
            const int ticksPerBar = kKorgPpqn * num;
            const int barIdx = (currentTick / std::max(1, ticksPerBar)) + 1;
            const int beatIdx = ((currentTick % std::max(1, ticksPerBar)) / kKorgPpqn) + 1;
            currentBar_.store(barIdx, std::memory_order_relaxed);
            currentBeat_.store(beatIdx, std::memory_order_relaxed);
        } else {
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
    }
}

} // namespace prosound::core
