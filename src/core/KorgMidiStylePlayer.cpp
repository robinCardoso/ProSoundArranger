#include "KorgMidiStylePlayer.hpp"

#include <algorithm>
#include <vector>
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

    struct Ev {
        int tick;
        int ch;
        std::uint8_t status;
        std::uint8_t d1;
        std::uint8_t d2;
    };
    std::vector<Ev> evs;
    for (const auto& track : localDoc.tracks) {
        for (const auto& e : track.events) {
            evs.push_back(Ev{static_cast<int>(e.tick), track.midiChannel, e.status, e.data1, e.data2});
        }
    }
    std::stable_sort(evs.begin(), evs.end(),
                     [](const Ev& a, const Ev& b) { return a.tick < b.tick; });

    const int lengthTicks = std::max(1, localDoc.lengthTicks);
    const int num = std::max(1, localDoc.numerator);
    const int ticksPerBar = kKorgPpqn * num;

    int idx = 0;
    int loopTick = 0;
    double accUs = 0.0;
    auto last = std::chrono::steady_clock::now();

    while (playing_.load(std::memory_order_relaxed)) {
        const auto now = std::chrono::steady_clock::now();
        const double dt = std::chrono::duration<double, std::micro>(now - last).count();
        last = now;
        accUs += dt;

        const int curBpm = std::max(30, bpm_.load(std::memory_order_relaxed));
        const double usPerTick =
            (60.0 * 1'000'000.0) / (static_cast<double>(curBpm) * static_cast<double>(kKorgPpqn));

        bool advanced = false;
        while (accUs >= usPerTick) {
            accUs -= usPerTick;
            advanced = true;
            const int root = chordRootSemitones_.load(std::memory_order_relaxed);
            while (idx < static_cast<int>(evs.size()) && evs[static_cast<std::size_t>(idx)].tick <= loopTick) {
                const Ev& ev = evs[static_cast<std::size_t>(idx)];
                if (sender_) {
                    std::uint8_t d1 = ev.d1;
                    if (ev.status == 0x90 || ev.status == 0x80) {
                        const bool drum = (ev.ch == 9 || ev.ch == 10);
                        d1 = static_cast<std::uint8_t>(transposeNoteForTrack(ev.d1, drum, root));
                    }
                    sender_(ev.ch, ev.status, d1, ev.d2, localTrust);
                }
                ++idx;
            }
            ++loopTick;
            if (loopTick >= lengthTicks) {
                loopTick = 0;
                idx = 0;
                const int pend = pendingElement_.exchange(-1, std::memory_order_relaxed);
                if (pend >= 0) {
                    activeElement_.store(pend, std::memory_order_relaxed);
                }
            }
        }

        if (advanced) {
            const int barIdx = (loopTick / ticksPerBar) + 1;
            const int beatIdx = ((loopTick % ticksPerBar) / kKorgPpqn) + 1;
            currentBar_.store(barIdx, std::memory_order_relaxed);
            currentBeat_.store(beatIdx, std::memory_order_relaxed);
        } else {
            std::this_thread::sleep_for(std::chrono::microseconds(300));
        }
    }
}

} // namespace prosound::core
