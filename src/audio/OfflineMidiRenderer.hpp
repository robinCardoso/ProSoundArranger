#pragma once

#include "audio/ISoundSource.hpp"
#include "core/MidiFilePlayer.hpp"

#include <cstdint>
#include <string>

namespace prosound::audio {

struct OfflineRenderStats {
    bool success{false};
    std::uint64_t totalFrames{0};
    double peak{0.0};
    double rms{0.0};
    bool allFinite{true};
    std::uint64_t droppedCommands{0};
};

/// Deterministic offline renderer: steps MidiFilePlayer in fixed sample blocks
/// and writes interleaved stereo 16-bit PCM WAV without touching audio hardware.
class OfflineMidiRenderer {
public:
    static OfflineRenderStats renderToWav(
        core::MidiFilePlayer& player,
        ISoundSource& source,
        const std::string& wavPath,
        std::uint32_t sampleRate = 48000,
        double maxSeconds = 0.0,
        std::uint32_t blockSize = 512);
};

} // namespace prosound::audio
