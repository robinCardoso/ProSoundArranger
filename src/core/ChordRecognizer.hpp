#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace prosound::core {

struct ChordResult {
    bool valid{false};
    int root{-1};        // 0..11 (C=0 .. B=11), -1 if invalid
    int bass{-1};        // 0..11, -1 if invalid
    std::string name{"---"};
    int quality{0};      // indice do template em ChordRecognizer.cpp (0=Major,1=Minor,...)
};

/// Deterministic, pure-C++ chord recognizer from active MIDI notes.
/// Normalizes octaves/inversions via 12-bit pitch-class masks.
class ChordRecognizer {
public:
    void noteOn(std::uint8_t note, std::uint8_t velocity) noexcept;
    void noteOff(std::uint8_t note) noexcept;
    void clear() noexcept;

    int activeNoteCount() const noexcept;
    ChordResult recognize() const;

private:
    std::array<bool, 128> activeNotes_{};
};

} // namespace prosound::core
