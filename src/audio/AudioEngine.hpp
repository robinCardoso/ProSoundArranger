#pragma once

#include "core/ArrangerCore.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace prosound::audio {

class ISoundSource;

enum class AudioBackend : std::uint8_t {
    Wasapi = 0,
    Asio
};

enum class AudioStatus : std::uint8_t {
    Uninitialized = 0,
    Ready,
    Unavailable,
    Busy,
    Error
};

struct AudioDeviceInfo {
    std::string name;
    std::uint32_t index{0};
    bool isDefault{false};
};

struct AudioConfig {
    AudioBackend backend{AudioBackend::Wasapi};
    std::uint32_t deviceIndex{0};
    bool useDefaultDevice{true};
    std::uint32_t sampleRate{48000};
    std::uint32_t bufferSize{512};
};

/// Real-time audio engine wrapping miniaudio (WASAPI backend on Windows)
/// and providing an abstraction layer prepared for ASIO.
class AudioEngine {
public:
    explicit AudioEngine(core::ArrangerCore& core);
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool initialize(std::uint32_t sampleRate = 48000, std::uint32_t channels = 2);
    bool reconfigure(const AudioConfig& config);
    void shutdown();

    void setSoundSource(ISoundSource* source) noexcept { activeSource_.store(source, std::memory_order_release); }

    bool isInitialized() const noexcept { return initialized_; }
    bool isBackendAvailable() const noexcept;
    bool isBackendSupported(AudioBackend backend) const noexcept;
    std::vector<AudioDeviceInfo> enumerateDevices(AudioBackend backend) const;

    AudioStatus status() const noexcept { return status_; }
    std::string lastError() const { return lastError_; }
    AudioConfig currentConfig() const noexcept { return config_; }
    double estimatedLatencyMs() const noexcept;

    // Real-time safe callback entry point
    void processAudio(float* outputBuffer, std::uint32_t frameCount, std::uint32_t channels) noexcept;
    std::uint64_t totalFramesProcessed() const noexcept { return totalFramesProcessed_.load(std::memory_order_relaxed); }
    std::uint32_t sampleRate() const noexcept { return sampleRate_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    core::ArrangerCore& core_;
    AudioConfig config_{};
    std::uint32_t sampleRate_{48000};
    AudioStatus status_{AudioStatus::Uninitialized};
    std::string lastError_;
    bool initialized_{false};

    // Real-time clock & tone state (accessed only from audio thread)
    bool playing_{false};
    std::uint8_t activeVariation_{0};
    std::uint32_t currentBar_{1};
    std::uint32_t currentBeat_{1};
    double sampleCounter_{0.0};
    double phase_{0.0};
    std::uint32_t minFrames_{0};
    std::uint32_t maxFrames_{0};
    std::atomic<ISoundSource*> activeSource_{nullptr};
    std::atomic<std::uint64_t> totalFramesProcessed_{0};
};

} // namespace prosound::audio
