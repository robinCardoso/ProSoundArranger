#include "KorgMidiStylePlayer.hpp"

#include <algorithm>
#include <array>
#include <vector>
#include <chrono>
#include <cmath>

namespace prosound::core {

namespace {

// ChordQuality (indice dos templates de ChordRecognizer) -> slot da KorgChordTable.
int korgChordSlotForQuality(int q) noexcept {
    switch (q) {
    case 0: return 0;   // Major
    case 1: return 7;   // Minor
    case 2: return 15;  // Diminished
    case 3: return 0;   // Augmented (fallback Maj)
    case 4: return 4;   // Sus2
    case 5: return 4;   // Sus4
    case 6: return 2;   // Maj7
    case 7: return 12;  // Dominant7
    case 8: return 9;   // Minor7
    case 9: return 9;   // mMaj7
    case 10: return 15; // dim7
    case 11: return 15; // m7b5
    case 12: return 0;  // 6
    case 13: return 7;  // m6
    case 14: return 0;  // add9
    default: return 0;
    }
}

// Adapta o intervalo (em semitons a partir da raiz, estilo gravado em C) para a qualidade.
int adaptIntervalForQuality(int iv, int q) noexcept {
    switch (q) {
    case 1:  // Minor
    case 13: // m6
    case 9:  // mMaj7
        return (iv == 4) ? 3 : iv;
    case 8:  // m7
    case 11: // m7b5
        if (iv == 4) return 3;
        if (iv == 11) return 10;
        return iv;
    case 7: // Dominant7
        return (iv == 11) ? 10 : iv;
    case 5: // Sus4
        return (iv == 4) ? 5 : iv;
    case 2:  // Diminished
    case 10: // dim7
        if (iv == 4) return 3;
        if (iv == 7) return 6;
        return iv;
    default:
        return iv;
    }
}

int fitNoteIntoRange(int note, int lo, int hi) noexcept {
    int out = note;
    while (out < lo && out + 12 <= 127) out += 12;
    while (out > hi && out - 12 >= 0) out -= 12;
    return std::clamp(out, 0, 127);
}

// Transposicao NTT do KORG (estilos gravados em C -> sourceRoot 0).
// Drum/Perc nunca transpõem; NTT tipo Fixed ((ntt>>5)&7)==1 nao transpõe.
int transposeKorgNote(int srcNote, int trackId, bool drumPerc,
                      const KorgTrackConfig* cfgs, int cfgCount,
                      int root, int quality, int bass, bool chordValid,
                      bool bassInversion) noexcept {
    const int clampedSrc = std::clamp(srcNote, 0, 127);
    if (drumPerc || trackId <= 1) return clampedSrc;
    if (!chordValid || root < 0 || root > 11) return clampedSrc;
    int ntt = 0, keyLo = 0, keyHi = 127;
    if (cfgs && trackId >= 0 && trackId < cfgCount) {
        ntt = cfgs[trackId].ntt;
        keyLo = cfgs[trackId].keyLo;
        keyHi = cfgs[trackId].keyHi;
    }
    if (((ntt >> 5) & 0x07) == 1) return clampedSrc; // NTT Fixed
    const int srcPc = ((clampedSrc % 12) + 12) % 12;
    constexpr int basePc = 0; // sourceRoot: estilos Korg gravados em C
    const int interval = (srcPc - basePc + 12) % 12;
    int delta = 0;
    if (trackId == 2) { // Bass: fundamental (root) ou inversao (nota mais grave) com BASS INVERSION
        const int b = (bassInversion && bass >= 0 && bass <= 11) ? bass : root;
        delta = (b - basePc + 12) % 12;
        if (delta > 6 || (basePc >= 5 && delta >= 5)) delta -= 12;
    } else {
        const int nttTable = ntt & 0x1F;
        const int adapted = adaptIntervalForQuality(interval, quality);
        const int targetPc = (root + adapted) % 12;
        delta = (targetPc - srcPc + 12) % 12;
        if (nttTable == 2 && adapted == 4 && delta > 5) delta -= 12;
        else if (delta > 6) delta -= 12;
    }
    int out = clampedSrc + delta;
    const int lo = std::clamp(keyLo, 0, 127);
    const int hi = std::clamp(keyHi, 0, 127);
    if (hi > lo) out = fitNoteIntoRange(out, lo, hi);
    return std::clamp(out, 0, 127);
}

} // namespace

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
        // BPM 0 no arquivo (ex.: Ballada 1): usa 120 SO no relogio interno para o
        // scheduler andar; o display continua lendo 0 do arquivo.
        bpm_.store(doc_.tempoBpm > 0 ? doc_.tempoBpm : 120, std::memory_order_relaxed);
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

void KorgMidiStylePlayer::setChord(int root0To11, int quality, int bass0To11, bool valid) noexcept {
    chordValid_.store(valid, std::memory_order_relaxed);
    if (!valid) {
        return;
    }
    chordRoot_.store(((root0To11 % 12) + 12) % 12, std::memory_order_relaxed);
    chordQuality_.store(quality, std::memory_order_relaxed);
    chordBass_.store((bass0To11 >= 0 && bass0To11 <= 11) ? bass0To11 : -1,
                     std::memory_order_relaxed);
}

void KorgMidiStylePlayer::requestElement(KorgStyleElementId elem) noexcept {
    setActiveElement(elem);
}

void KorgMidiStylePlayer::setActiveElement(KorgStyleElementId elem) noexcept {
    const int idx = static_cast<int>(elem);
    if (idx >= static_cast<int>(KorgStyleElementId::Var1) &&
        idx <= static_cast<int>(KorgStyleElementId::Var4)) {
        variationElement_.store(idx, std::memory_order_relaxed);
    }
    pendingElement_.store(idx, std::memory_order_relaxed);
}

void KorgMidiStylePlayer::setActiveElementImmediate(KorgStyleElementId elem) noexcept {
    const int idx = static_cast<int>(elem);
    if (idx >= static_cast<int>(KorgStyleElementId::Var1) &&
        idx <= static_cast<int>(KorgStyleElementId::Var4)) {
        variationElement_.store(idx, std::memory_order_relaxed);
    }
    activeElement_.store(idx, std::memory_order_relaxed);
    pendingElement_.store(-1, std::memory_order_relaxed);
    pendingCv_.store(-1, std::memory_order_relaxed);
}

void KorgMidiStylePlayer::setActiveCv(int cv) noexcept {
    pendingCv_.store(cv, std::memory_order_relaxed);
}

int KorgMidiStylePlayer::effectiveTrackVolume(int trackId) const noexcept {
    if (trackId < 0 || trackId >= 8) {
        return 100;
    }
    if (trackMuted_[trackId].load(std::memory_order_relaxed)) {
        return 0;
    }
    const int overrideVal = trackVolumeOverride_[trackId].load(std::memory_order_relaxed);
    const int value = (overrideVal >= 0) ? overrideVal
                                          : trackExpression_[trackId].load(std::memory_order_relaxed);
    return std::clamp(value, 0, 127);
}

void KorgMidiStylePlayer::sendTrackVolume(int trackId) noexcept {
    if (trackId < 0 || trackId >= 8 || !sender_) {
        return;
    }
    const int ch = activeChannel_[trackId].load(std::memory_order_relaxed);
    if (ch < 0) {
        return;
    }
    sender_(ch, static_cast<std::uint8_t>(0xB0 | (ch & 0x0F)), 7,
            static_cast<std::uint8_t>(scaledTrackVolume(trackId)),
            midi::MappingTrustStatus::Draft);
}

namespace {
int korgTrackIdForChannel(int ch) noexcept {
    switch (ch) {
    case 9: return 0;  // Drum
    case 10: return 1; // Perc
    case 8: return 2;  // Bass
    case 11: return 3; // Acc1
    case 12: return 4; // Acc2
    case 13: return 5; // Acc3
    case 14: return 6; // Acc4
    case 15: return 7; // Acc5
    default: return -1;
    }
}
} // namespace

void KorgMidiStylePlayer::setTrackMute(int trackId, bool muted) noexcept {
    if (trackId < 0 || trackId >= 8) {
        return;
    }
    trackMuted_[trackId].store(muted, std::memory_order_relaxed);
    sendTrackVolume(trackId);
}

void KorgMidiStylePlayer::setTrackVolume(int trackId, int volume) noexcept {
    if (trackId < 0 || trackId >= 8) {
        return;
    }
    trackVolumeOverride_[trackId].store(std::clamp(volume, -1, 127), std::memory_order_relaxed);
    sendTrackVolume(trackId);
}

bool KorgMidiStylePlayer::setTrackMuteByChannel(int channel, bool muted) noexcept {
    const int id = korgTrackIdForChannel(channel);
    if (id < 0) {
        return false;
    }
    setTrackMute(id, muted);
    return true;
}

bool KorgMidiStylePlayer::setTrackVolumeByChannel(int channel, int volume) noexcept {
    const int id = korgTrackIdForChannel(channel);
    if (id < 0) {
        return false;
    }
    setTrackVolume(id, volume);
    return true;
}

int KorgMidiStylePlayer::scaledTrackVolume(int trackId) const noexcept {
    const int base = effectiveTrackVolume(trackId);
    const int fade = std::clamp(fadeGainPermille_.load(std::memory_order_relaxed), 0, 1000);
    const int master = std::clamp(masterGainPermille_.load(std::memory_order_relaxed), 0, 1000);
    const int style = std::clamp(styleBalanceGainPermille_.load(std::memory_order_relaxed), 0, 1000);
    const long long div = 1000LL * 1000LL * 1000LL;
    const long long v = static_cast<long long>(base) * fade * master * style;
    return static_cast<int>(std::clamp<long long>((v + div / 2) / div, 0, 127));
}

void KorgMidiStylePlayer::setMasterGainPermille(int permille) noexcept {
    masterGainPermille_.store(std::clamp(permille, 0, 1000), std::memory_order_relaxed);
    for (int i = 0; i < 8; ++i) sendTrackVolume(i);
}

void KorgMidiStylePlayer::setStyleBalanceGainPermille(int permille) noexcept {
    styleBalanceGainPermille_.store(std::clamp(permille, 0, 1000), std::memory_order_relaxed);
    for (int i = 0; i < 8; ++i) sendTrackVolume(i);
}

void KorgMidiStylePlayer::armFadeIn(int ms) noexcept {
    fadeGainPermille_.store(0, std::memory_order_relaxed);
    fadeTarget_.store(1000, std::memory_order_relaxed);
    fadeDurationMs_.store(std::max(0, ms), std::memory_order_relaxed);
}

void KorgMidiStylePlayer::startFadeOut(int ms) noexcept {
    if (!playing_.load(std::memory_order_relaxed)) {
        return;
    }
    fadeTarget_.store(0, std::memory_order_relaxed);
    fadeDurationMs_.store(std::max(0, ms), std::memory_order_relaxed);
}

void KorgMidiStylePlayer::cancelFade() noexcept {
    fadeGainPermille_.store(1000, std::memory_order_relaxed);
    fadeTarget_.store(1000, std::memory_order_relaxed);
    fadeDurationMs_.store(0, std::memory_order_relaxed);
}

void KorgMidiStylePlayer::resetToBarStart() noexcept {
    resetRequested_.store(true, std::memory_order_relaxed);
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
    if (fadeTarget_.load(std::memory_order_relaxed) == 0) {
        // Fade-out anterior terminou: volta ao volume cheio para o proximo start.
        fadeGainPermille_.store(1000, std::memory_order_relaxed);
        fadeTarget_.store(1000, std::memory_order_relaxed);
        fadeDurationMs_.store(0, std::memory_order_relaxed);
    }
    if (worker_.joinable()) {
        worker_.join(); // restos de um loop que parou sozinho (ENDING)
    }
    worker_ = std::thread(&KorgMidiStylePlayer::runLoop, this);
}

void KorgMidiStylePlayer::stop() {
    const bool wasPlaying = playing_.exchange(false);
    if (worker_.joinable()) {
        worker_.join(); // sempre junta: o loop pode ter parado sozinho (ENDING)
    }
    if (wasPlaying && panicCb_) {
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
        int trackId;
        bool drumPerc;
    };
    auto buildEvs = [](const QList<KorgStyleTrackData>& tracks) {
        std::vector<Ev> v;
        for (int t = 0; t < tracks.size(); ++t) {
            const auto& track = tracks[t];
            for (const auto& e : track.events) {
                v.push_back(Ev{static_cast<int>(e.tick), track.midiChannel, e.status, e.data1, e.data2,
                               std::clamp(t, 0, 7), track.isDrumOrPerc});
            }
        }
        std::stable_sort(v.begin(), v.end(), [](const Ev& a, const Ev& b) { return a.tick < b.tick; });
        return v;
    };

    // Notas ativas: (canal, nota original) -> nota enviada (note-off com a nota transposta certa).
    std::array<std::array<int, 128>, 16> activeOut{};
    for (auto& row : activeOut) row.fill(-1);
    auto flushActive = [&]() {
        if (sender_) {
            for (int c = 0; c < 16; ++c) {
                for (int n = 0; n < 128; ++n) {
                    const int out = activeOut[c][n];
                    if (out >= 0) {
                        sender_(c, static_cast<std::uint8_t>(0x80 | c),
                                static_cast<std::uint8_t>(out), 0, localTrust);
                        activeOut[c][n] = -1;
                    }
                }
            }
        } else {
            for (auto& row : activeOut) row.fill(-1);
        }
    };

    // Fase 4 - MANUAL BASS: libera o canal de uma trilha e toca a nota manual do baixo.
    int lastManualBassMode = -1;
    int manualBassNote = -1;
    int manualBassChan = -1;
    auto flushChannel = [&](int ch) {
        if (!sender_ || ch < 0 || ch > 15) return;
        for (int n = 0; n < 128; ++n) {
            const int out = activeOut[ch][n];
            if (out >= 0) {
                sender_(ch, static_cast<std::uint8_t>(0x80 | ch),
                        static_cast<std::uint8_t>(out), 0, localTrust);
                activeOut[ch][n] = -1;
            }
        }
    };
    auto setManualBassNote = [&](int ch, int newNote) {
        if (sender_ && manualBassNote >= 0 && manualBassChan >= 0) {
            sender_(manualBassChan, static_cast<std::uint8_t>(0x80 | manualBassChan),
                    static_cast<std::uint8_t>(manualBassNote), 0, localTrust);
            if (manualBassChan <= 15 && manualBassNote >= 0 && manualBassNote < 128) {
                activeOut[manualBassChan][manualBassNote] = -1;
            }
        }
        manualBassNote = newNote;
        manualBassChan = ch;
        if (sender_ && newNote >= 0 && ch >= 0 && ch <= 15) {
            sender_(ch, static_cast<std::uint8_t>(0x90 | ch),
                    static_cast<std::uint8_t>(newNote), 100, localTrust);
            if (newNote < 128) activeOut[ch][newNote] = newNote;
        }
    };
    // Bank/PC por trilha ANTES das notas (Korg: CC0=MSB, CC32=LSB, PC).
    auto sendBankPc = [&](const QList<KorgStyleTrackData>& tracks) {
        if (!sender_) return;
        const int nTracks = std::min(static_cast<int>(tracks.size()), 8);
        for (int i = 0; i < nTracks; ++i) {
            const auto& track = tracks[i];
            const int ch = track.midiChannel;
            if (ch < 0 || ch > 15) continue;
            sender_(ch, static_cast<std::uint8_t>(0xB0 | ch), 0,
                    static_cast<std::uint8_t>(track.msb & 0x7F), localTrust);
            sender_(ch, static_cast<std::uint8_t>(0xB0 | ch), 32,
                    static_cast<std::uint8_t>(track.lsb & 0x7F), localTrust);
            sender_(ch, static_cast<std::uint8_t>(0xC0 | ch),
                    static_cast<std::uint8_t>(track.program & 0x7F), 0, localTrust);
            // Fase 2 (Mixer): aplica o volume do estilo (TrackConfig expression) por trilha.
            sender_(ch, static_cast<std::uint8_t>(0xB0 | ch), 7,
                    static_cast<std::uint8_t>(scaledTrackVolume(i)), localTrust);
        }
    };

    const bool useElements = !localDoc.elements.isEmpty();
    int baseVar = std::clamp(variationElement_.load(std::memory_order_relaxed), 0, 3);
    int curElem = useElements
        ? std::clamp(activeElement_.load(std::memory_order_relaxed), 0,
                     static_cast<int>(localDoc.elements.size()) - 1)
        : -1;
    int curCv = 0;
    if (curElem >= static_cast<int>(KorgStyleElementId::Var1) &&
        curElem <= static_cast<int>(KorgStyleElementId::Var4)) {
        baseVar = curElem;
    }

    auto sectionTracks = [&](int elem, int cv) -> QList<KorgStyleTrackData> {
        if (!useElements) return localDoc.tracks;
        if (elem < 0 || elem >= localDoc.elements.size()) return {};
        const KorgStyleElement& el = localDoc.elements[elem];
        if (el.cvs.isEmpty()) return {};
        int c = std::clamp(cv, 0, static_cast<int>(el.cvs.size()) - 1);
        if (!el.cvs[c].available) {
            c = -1;
            for (int i = 0; i < el.cvs.size(); ++i) {
                if (el.cvs[i].available) { c = i; break; }
            }
        }
        if (c < 0) return {};
        return el.cvs[c].tracks;
    };
    auto sectionLength = [&](int elem, int cv) -> int {
        if (useElements && elem >= 0 && elem < localDoc.elements.size()) {
            const KorgStyleElement& el = localDoc.elements[elem];
            if (!el.cvs.isEmpty()) {
                return std::max(1, el.cvs[std::clamp(cv, 0, static_cast<int>(el.cvs.size()) - 1)].lengthTicks);
            }
        }
        return std::max(1, localDoc.lengthTicks);
    };
    auto sectionNumerator = [&](int elem) -> int {
        if (useElements && elem >= 0 && elem < localDoc.elements.size()) {
            return std::max(1, localDoc.elements[elem].numerator);
        }
        return std::max(1, localDoc.numerator);
    };
    // Ordinais: Intro1=4,Intro2=5,Fill1=6,Fill2=7,Ending1=8,Ending2=9,Break=10,
    // Intro3=11,Ending3=12,Fill3=13,Fill4=14.
    auto isEndingElem = [](int e) { return e == 8 || e == 9 || e == 12; };
    auto isOneShot = [](int e) {
        return e == 4 || e == 5 || e == 11 /*Intro*/ ||
               e == 6 || e == 7 || e == 13 || e == 14 /*Fill*/ ||
               e == 10 /*Break*/;
    };

    // CV do elemento para a qualidade do acorde (ChordTable; fallback 1o CV valido).
    auto cvForQuality = [&](int elemIdx, int quality) -> int {
        if (!useElements || elemIdx < 0 || elemIdx >= static_cast<int>(localDoc.elements.size())) {
            return -1;
        }
        const KorgStyleElement& el = localDoc.elements[elemIdx];
        if (el.cvs.isEmpty()) return -1;
        int cv = 0;
        const int slot = korgChordSlotForQuality(quality);
        if (slot >= 0 && slot < el.chordTable.entryCount) {
            cv = el.chordTable.entries[slot];
        }
        if (cv < 0 || cv >= static_cast<int>(el.cvs.size()) || !el.cvs[cv].available) {
            cv = 0;
            for (int i = 0; i < el.cvs.size(); ++i) {
                if (el.cvs[i].available) { cv = i; break; }
            }
        }
        return cv;
    };

    QList<KorgStyleTrackData> section;
    std::vector<Ev> evs;
    int lengthTicks = 1;
    int ticksPerBar = kKorgPpqn;
    int idx = 0;
    int loopTick = 0;
    const KorgTrackConfig* cfgPtr = nullptr;
    int cfgCount = 0;
    // (Re)monta uma secao/CV: solta notas ativas, trilhas, eventos, Bank/PC e compasso.
    auto applySection = [&](int elem, int cv) {
        flushActive();
        manualBassNote = -1;
        manualBassChan = -1;
        curElem = elem;
        curCv = cv;
        section = sectionTracks(curElem, curCv);
        const int nTracksCfg = std::min<int>(static_cast<int>(section.size()), 8);
        for (int i = 0; i < nTracksCfg; ++i) {
            activeChannel_[i].store(section[i].midiChannel, std::memory_order_relaxed);
            trackExpression_[i].store(std::clamp(section[i].expression, 0, 127),
                                      std::memory_order_relaxed);
        }
        evs = buildEvs(section);
        sendBankPc(section);
        lengthTicks = sectionLength(curElem, curCv);
        ticksPerBar = kKorgPpqn * sectionNumerator(curElem);
        totalBars_.store(std::max(1, lengthTicks / std::max(1, ticksPerBar)),
                         std::memory_order_relaxed);
        cfgPtr = nullptr;
        cfgCount = 0;
        if (useElements && curElem >= 0 && curElem < static_cast<int>(localDoc.elements.size())) {
            const auto& tcf = localDoc.elements[curElem].trackCfg;
            cfgPtr = tcf.constData();
            cfgCount = static_cast<int>(tcf.size());
        }
        idx = 0;
        loopTick = 0;
        activeElement_.store(curElem, std::memory_order_relaxed);
    };
    if (useElements && chordValid_.load(std::memory_order_relaxed)) {
        const int d = cvForQuality(curElem, chordQuality_.load(std::memory_order_relaxed));
        if (d >= 0) curCv = d;
    }
    applySection(curElem, curCv);
    double accUs = 0.0;
    auto last = std::chrono::steady_clock::now();
    double fadeGain = std::clamp(fadeGainPermille_.load(std::memory_order_relaxed), 0, 1000) / 1000.0;
    double lastSentFadeGain = fadeGain;

    auto resolveCv = [&](int elem, int pcv) -> int {
        int eff = pcv;
        if (eff < 0 && useElements && chordValid_.load(std::memory_order_relaxed)) {
            eff = cvForQuality(elem, chordQuality_.load(std::memory_order_relaxed));
        }
        return eff < 0 ? 0 : eff;
    };

    int lastQualityForCv = -1;
    while (playing_.load(std::memory_order_relaxed)) {
        if (resetRequested_.exchange(false, std::memory_order_relaxed)) {
            applySection(curElem, curCv); // RESET: volta ao compasso 1
        }
        const auto now = std::chrono::steady_clock::now();
        const double dt = std::chrono::duration<double, std::micro>(now - last).count();
        last = now;
        accUs += dt;

        const int curBpm = std::max(30, bpm_.load(std::memory_order_relaxed));
        const double usPerTick =
            (60.0 * 1'000'000.0) / (static_cast<double>(curBpm) * static_cast<double>(kKorgPpqn));

        // Fase 3 - FADE IN/OUT: rampa de volume (CC7) em todas as trilhas ativas.
        {
            const int targetPm = std::clamp(fadeTarget_.load(std::memory_order_relaxed), 0, 1000);
            const double target = static_cast<double>(targetPm) / 1000.0;
            if (fadeGain != target) {
                const int durMs = std::max(1, fadeDurationMs_.load(std::memory_order_relaxed));
                const double step = (dt / 1000.0) / static_cast<double>(durMs);
                fadeGain = (fadeGain < target) ? std::min(target, fadeGain + step)
                                               : std::max(target, fadeGain - step);
                if (std::abs(fadeGain - lastSentFadeGain) >= 0.01 || fadeGain == target) {
                    lastSentFadeGain = fadeGain;
                    fadeGainPermille_.store(static_cast<int>(std::lround(fadeGain * 1000.0)),
                                            std::memory_order_relaxed);
                    if (sender_) {
                        for (int ti = 0; ti < 8; ++ti) {
                            const int ch = activeChannel_[ti].load(std::memory_order_relaxed);
                            if (ch < 0) continue;
                            sender_(ch, static_cast<std::uint8_t>(0xB0 | (ch & 0x0F)), 7,
                                    static_cast<std::uint8_t>(scaledTrackVolume(ti)), localTrust);
                        }
                    }
                }
                if (targetPm == 0 && fadeGain <= 0.0001) {
                    playing_.store(false, std::memory_order_relaxed);
                    if (panicCb_) panicCb_();
                    break;
                }
            }
        }

        // Acorde: troca de CV (VAR) agendada para a proxima virada de compasso.
        const bool chordOk = chordValid_.load(std::memory_order_relaxed);
        const int chordQ = chordQuality_.load(std::memory_order_relaxed);
        const int chordR = chordRoot_.load(std::memory_order_relaxed);
        const int chordB = chordBass_.load(std::memory_order_relaxed);
        const bool bassInv = bassInversion_.load(std::memory_order_relaxed);
        const bool isVarCur = useElements &&
            (curElem >= static_cast<int>(KorgStyleElementId::Var1) &&
             curElem <= static_cast<int>(KorgStyleElementId::Var4));
        if (chordOk && isVarCur && chordQ != lastQualityForCv) {
            lastQualityForCv = chordQ;
            const int desired = cvForQuality(curElem, chordQ);
            if (desired >= 0 && desired != curCv &&
                pendingElement_.load(std::memory_order_relaxed) < 0) {
                pendingCv_.store(desired, std::memory_order_relaxed);
            }
        }

        // Fase 4 - MANUAL BASS: silencia a trilha Bass do estilo e toca a nota manual do baixo.
        {
            const bool manualOn = manualBass_.load(std::memory_order_relaxed);
            if (lastManualBassMode != (manualOn ? 1 : 0)) {
                if (manualOn) {
                    flushChannel(activeChannel_[2].load(std::memory_order_relaxed));
                }
                setManualBassNote(-1, -1);
                lastManualBassMode = manualOn ? 1 : 0;
            }
            if (manualOn) {
                const int ch = activeChannel_[2].load(std::memory_order_relaxed);
                int desired = -1;
                if (chordOk && chordR >= 0 && chordR <= 11) {
                    const int pc = (bassInv && chordB >= 0 && chordB <= 11) ? chordB : chordR;
                    desired = 48 + pc; // C3..B3
                }
                if (desired != manualBassNote || ch != manualBassChan) {
                    setManualBassNote(ch, desired);
                }
            }
        }

        bool advanced = false;
        while (accUs >= usPerTick) {
            accUs -= usPerTick;
            advanced = true;

            const bool endingCur = useElements && isEndingElem(curElem);
            const bool oneShotCur = useElements && isOneShot(curElem);
            // Durante INTRO/FILL/BREAK o pedido vira DESTINO (one-shot termina antes);
            // durante ENDING a troca cancela o ending na virada.
            const bool canApplyPending = !oneShotCur || endingCur;
            if (canApplyPending && ticksPerBar > 0 && (loopTick % ticksPerBar) == 0) {
                const int pend = pendingElement_.exchange(-1, std::memory_order_relaxed);
                const int pcv = pendingCv_.exchange(-1, std::memory_order_relaxed);
                if (pend >= 0 && useElements) {
                    const int elem =
                        std::clamp(pend, 0, static_cast<int>(localDoc.elements.size()) - 1);
                    if (elem >= static_cast<int>(KorgStyleElementId::Var1) &&
                        elem <= static_cast<int>(KorgStyleElementId::Var4)) {
                        baseVar = elem; // nova variacao base p/ retorno dos one-shots
                    }
                    applySection(elem, resolveCv(elem, pcv));
                } else if (pcv >= 0 && useElements) {
                    applySection(curElem, pcv); // troca de CV pelo acorde
                }
            }

            while (idx < static_cast<int>(evs.size()) &&
                   evs[static_cast<std::size_t>(idx)].tick <= loopTick) {
                const Ev& ev = evs[static_cast<std::size_t>(idx)];
                const bool accompOff = !accompEnabled_.load(std::memory_order_relaxed);
                const bool manualBassOn = manualBass_.load(std::memory_order_relaxed);
                if (sender_ && !(manualBassOn && ev.trackId == 2) && !(accompOff && ev.ch != 9)) {
                    std::uint8_t outD1 = ev.d1;
                    const int type = ev.status & 0xF0;
                    if (type == 0x80 || type == 0x90) {
                        const int chIdx = ev.ch & 15;
                        const bool isOff = (type == 0x80) || ev.d2 == 0;
                        if (!isOff) {
                            const int out = transposeKorgNote(ev.d1, ev.trackId, ev.drumPerc,
                                                              cfgPtr, cfgCount, chordR, chordQ,
                                                              chordB, chordOk, bassInv);
                            activeOut[chIdx][ev.d1 & 0x7F] = out;
                            outD1 = static_cast<std::uint8_t>(out);
                        } else {
                            const int prev = activeOut[chIdx][ev.d1 & 0x7F];
                            const int out = (prev >= 0)
                                ? prev
                                : transposeKorgNote(ev.d1, ev.trackId, ev.drumPerc, cfgPtr,
                                                    cfgCount, chordR, chordQ, chordB, chordOk, bassInv);
                            activeOut[chIdx][ev.d1 & 0x7F] = -1;
                            outD1 = static_cast<std::uint8_t>(out);
                        }
                    }
                    // ACCOMP OFF: so Drums (canal 9) passam (em qualquer secao).
                    sender_(ev.ch, ev.status, outD1, ev.d2, localTrust);
                }
                ++idx;
            }
            ++loopTick;
            if (loopTick >= lengthTicks) {
                if (endingCur) {
                    // ENDING toca ate o fim e para (panic).
                    playing_.store(false, std::memory_order_relaxed);
                    if (panicCb_) panicCb_();
                    break;
                }
                if (oneShotCur) {
                    // FILL/INTRO/BREAK: consome destino pedido durante o one-shot,
                    // senao volta para a variacao base ativa.
                    const int pend = pendingElement_.exchange(-1, std::memory_order_relaxed);
                    const int pcv = pendingCv_.exchange(-1, std::memory_order_relaxed);
                    int dest = baseVar;
                    if (pend >= 0) {
                        dest = std::clamp(pend, 0, static_cast<int>(localDoc.elements.size()) - 1);
                        if (dest >= static_cast<int>(KorgStyleElementId::Var1) &&
                            dest <= static_cast<int>(KorgStyleElementId::Var4)) {
                            baseVar = dest;
                        }
                    } else {
                        baseVar = std::clamp(variationElement_.load(std::memory_order_relaxed), 0, 3);
                        dest = baseVar;
                    }
                    applySection(dest, resolveCv(dest, pcv));
                } else {
                    loopTick = 0;
                    idx = 0;
                }
            }
            if (!playing_.load(std::memory_order_relaxed)) break;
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
    flushActive();
}

} // namespace prosound::core
