#include "audio/OfflineMidiRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <vector>

namespace prosound::audio {

namespace {
void writeLE32(std::ofstream& out, std::uint32_t v) {
    const char b[4] = {
        static_cast<char>(v & 0xFF),
        static_cast<char>((v >> 8) & 0xFF),
        static_cast<char>((v >> 16) & 0xFF),
        static_cast<char>((v >> 24) & 0xFF)
    };
    out.write(b, 4);
}
void writeLE16(std::ofstream& out, std::uint16_t v) {
    const char b[2] = {
        static_cast<char>(v & 0xFF),
        static_cast<char>((v >> 8) & 0xFF)
    };
    out.write(b, 2);
}
} // namespace

OfflineRenderStats OfflineMidiRenderer::renderToWav(
    core::MidiFilePlayer& player,
    ISoundSource& source,
    const std::string& wavPath,
    std::uint32_t sampleRate,
    double maxSeconds,
    std::uint32_t blockSize) {

    OfflineRenderStats stats;
    if (!player.isLoaded() || sampleRate == 0 || blockSize == 0) {
        return stats;
    }

    const double targetSec = (maxSeconds > 0.0)
        ? std::min(maxSeconds, player.durationSeconds() + 0.5)
        : (player.durationSeconds() + 0.5);
    const std::uint64_t totalFrames = static_cast<std::uint64_t>(targetSec * sampleRate);

    auto dispatch = [&](const core::MidiFileEvent& ev) {
        switch (ev.type) {
            case core::MidiFileEventType::NoteOn:
                source.noteOn(ev.channel, ev.data1, static_cast<float>(ev.data2) / 127.0f);
                break;
            case core::MidiFileEventType::NoteOff:
                source.noteOff(ev.channel, ev.data1);
                break;
            case core::MidiFileEventType::ControlChange:
                source.controlChange(ev.channel, ev.data1, ev.data2);
                break;
            case core::MidiFileEventType::ProgramChange: {
                core::MidiAddress addr{0, 0, ev.data1};
                if (ev.channel == 9) {
                    addr.msb = 1;
                    addr.lsb = 0;
                }
                source.selectPatchOnChannel(ev.channel, addr);
                break;
            }
            case core::MidiFileEventType::PitchBend:
                source.pitchBend(ev.channel, ev.pitch14);
                break;
        }
    };

    source.selectPatchOnChannel(9, core::MidiAddress{1, 0, 0});
    player.stop(dispatch);
    player.play();

    std::vector<float> fbuf(static_cast<std::size_t>(blockSize) * 2, 0.0f);
    std::vector<std::int16_t> pcm;
    pcm.reserve(static_cast<std::size_t>(totalFrames) * 2);

    double sumSq = 0.0;
    std::uint64_t rendered = 0;
    while (rendered < totalFrames) {
        const std::uint32_t frames = static_cast<std::uint32_t>(
            std::min<std::uint64_t>(blockSize, totalFrames - rendered));
        player.advanceFrames(frames, sampleRate, dispatch);
        source.renderAudio(fbuf.data(), frames, 2);

        for (std::uint32_t i = 0; i < frames * 2; ++i) {
            const float s = fbuf[i];
            if (!std::isfinite(s)) {
                stats.allFinite = false;
                pcm.push_back(0);
                continue;
            }
            const double absS = std::abs(static_cast<double>(s));
            if (absS > stats.peak) stats.peak = absS;
            sumSq += static_cast<double>(s) * static_cast<double>(s);
            const float clamped = std::clamp(s, -1.0f, 1.0f);
            pcm.push_back(static_cast<std::int16_t>(clamped * 32767.0f));
        }
        rendered += frames;
    }

    std::ofstream out(wavPath, std::ios::binary);
    if (!out.is_open()) {
        return stats;
    }
    const std::uint32_t dataBytes = static_cast<std::uint32_t>(pcm.size() * sizeof(std::int16_t));
    out.write("RIFF", 4);
    writeLE32(out, 36 + dataBytes);
    out.write("WAVE", 4);
    out.write("fmt ", 4);
    writeLE32(out, 16);
    writeLE16(out, 1); // PCM
    writeLE16(out, 2); // Stereo
    writeLE32(out, sampleRate);
    writeLE32(out, sampleRate * 4);
    writeLE16(out, 4);
    writeLE16(out, 16);
    out.write("data", 4);
    writeLE32(out, dataBytes);
    out.write(reinterpret_cast<const char*>(pcm.data()), static_cast<std::streamsize>(dataBytes));

    stats.success = out.good();
    stats.totalFrames = rendered;
    stats.rms = (rendered > 0) ? std::sqrt(sumSq / static_cast<double>(rendered * 2)) : 0.0;
    stats.droppedCommands = source.droppedCommands();
    return stats;
}

} // namespace prosound::audio
