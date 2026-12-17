#include "core/ChordRecognizer.hpp"

#include <algorithm>
#include <vector>

namespace prosound::core {

namespace {

constexpr std::array<const char*, 12> kNoteNames = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

struct ChordTemplate {
    std::uint16_t mask;
    const char* suffix;
};

// Bit i = semitone i above root (0 = root, 4 = major 3rd, 7 = fifth, etc.)
constexpr std::array<ChordTemplate, 15> kTemplates = {{
    { (1 << 0) | (1 << 4) | (1 << 7), "" },          // Major
    { (1 << 0) | (1 << 3) | (1 << 7), "m" },         // Minor
    { (1 << 0) | (1 << 3) | (1 << 6), "dim" },       // Diminished
    { (1 << 0) | (1 << 4) | (1 << 8), "aug" },       // Augmented
    { (1 << 0) | (1 << 2) | (1 << 7), "sus2" },      // Sus2
    { (1 << 0) | (1 << 5) | (1 << 7), "sus4" },      // Sus4
    { (1 << 0) | (1 << 4) | (1 << 7) | (1 << 11), "maj7" },  // Maj7
    { (1 << 0) | (1 << 4) | (1 << 7) | (1 << 10), "7" },     // Dominant 7
    { (1 << 0) | (1 << 3) | (1 << 7) | (1 << 10), "m7" },    // Minor 7
    { (1 << 0) | (1 << 3) | (1 << 7) | (1 << 11), "mMaj7" }, // Minor Maj7
    { (1 << 0) | (1 << 3) | (1 << 6) | (1 << 9),  "dim7" },  // Diminished 7
    { (1 << 0) | (1 << 3) | (1 << 6) | (1 << 10), "m7b5" },  // Half-diminished
    { (1 << 0) | (1 << 4) | (1 << 7) | (1 << 9),  "6" },     // Major 6
    { (1 << 0) | (1 << 3) | (1 << 7) | (1 << 9),  "m6" },    // Minor 6
    { (1 << 0) | (1 << 2) | (1 << 4) | (1 << 7),  "add9" }   // Add9
}};

std::uint16_t normalizeToRoot(std::uint16_t pcMask, int root) noexcept {
    std::uint16_t out = 0;
    for (int i = 0; i < 12; ++i) {
        if (pcMask & (1u << i)) {
            const int interval = (i - root + 12) % 12;
            out |= static_cast<std::uint16_t>(1u << interval);
        }
    }
    return out;
}

} // namespace

void ChordRecognizer::noteOn(std::uint8_t note, std::uint8_t velocity) noexcept {
    if (note >= 128) return;
    if (velocity == 0) {
        noteOff(note);
        return;
    }
    activeNotes_[note] = true;
}

void ChordRecognizer::noteOff(std::uint8_t note) noexcept {
    if (note >= 128) return;
    activeNotes_[note] = false;
}

void ChordRecognizer::clear() noexcept {
    activeNotes_.fill(false);
}

int ChordRecognizer::activeNoteCount() const noexcept {
    return static_cast<int>(std::count(activeNotes_.begin(), activeNotes_.end(), true));
}

ChordResult ChordRecognizer::recognize() const {
    std::uint16_t pcMask = 0;
    int lowestNote = -1;
    int distinctCount = 0;

    for (int n = 0; n < 128; ++n) {
        if (activeNotes_[n]) {
            if (lowestNote < 0) {
                lowestNote = n;
            }
            const int pc = n % 12;
            if ((pcMask & (1u << pc)) == 0) {
                pcMask |= static_cast<std::uint16_t>(1u << pc);
                ++distinctCount;
            }
        }
    }

    if (distinctCount < 3 || lowestNote < 0) {
        return ChordResult{false, -1, -1, "---"};
    }

    const int bassPc = lowestNote % 12;

    // Check bassPc first so root-position chords win over inversions (e.g. Am7 vs C6)
    std::vector<int> candidateRoots;
    candidateRoots.reserve(12);
    candidateRoots.push_back(bassPc);
    for (int r = 0; r < 12; ++r) {
        if (r != bassPc && (pcMask & (1u << r))) {
            candidateRoots.push_back(r);
        }
    }

    for (int root : candidateRoots) {
        const std::uint16_t norm = normalizeToRoot(pcMask, root);
        for (std::size_t qi = 0; qi < kTemplates.size(); ++qi) {
            const auto& tpl = kTemplates[qi];
            if (norm == tpl.mask) {
                std::string name = std::string(kNoteNames[root]) + tpl.suffix;
                if (root != bassPc) {
                    name += "/";
                    name += kNoteNames[bassPc];
                }
                return ChordResult{true, root, bassPc, name, static_cast<int>(qi)};
            }
        }
    }

    return ChordResult{false, -1, -1, "Unknown"};
}

} // namespace prosound::core
