#include "audio/AudioEngine.hpp"
#include "audio/ISoundSource.hpp"

#include <cmath>
#include <cstring>

#if defined(PROSOUND_HAVE_MINIAUDIO)
#include "miniaudio.h"
#endif

namespace prosound::audio {

struct AudioEngine::Impl {
#if defined(PROSOUND_HAVE_MINIAUDIO)
    ma_device device{};
    bool deviceInit{false};
#endif
};

#if defined(PROSOUND_HAVE_MINIAUDIO)
namespace {
void dataCallback(ma_device* pDevice, void* pOutput, const void* /*pInput*/, ma_uint32 frameCount) {
    auto* engine = static_cast<AudioEngine*>(pDevice->pUserData);
    auto* out = static_cast<float*>(pOutput);
    if (engine && out) {
        engine->processAudio(out, frameCount, pDevice->playback.channels);
    }
}
} // namespace
#endif

AudioEngine::AudioEngine(core::ArrangerCore& core)
    : impl_(std::make_unique<Impl>()), core_(core) {}

AudioEngine::~AudioEngine() {
    shutdown();
}

bool AudioEngine::isBackendAvailable() const noexcept {
#if defined(PROSOUND_HAVE_MINIAUDIO)
    return true;
#else
    return false;
#endif
}

bool AudioEngine::isBackendSupported(AudioBackend backend) const noexcept {
    if (backend == AudioBackend::Wasapi) {
        return isBackendAvailable();
    }
    // ASIO requires proprietary Steinberg ASIO SDK (not redistributed).
    return false;
}

std::vector<AudioDeviceInfo> AudioEngine::enumerateDevices(AudioBackend backend) const {
    std::vector<AudioDeviceInfo> result;
    if (backend != AudioBackend::Wasapi) {
        return result;
    }
#if defined(PROSOUND_HAVE_MINIAUDIO)
    ma_context context;
    if (ma_context_init(nullptr, 0, nullptr, &context) != MA_SUCCESS) {
        return result;
    }
    ma_device_info* pPlaybackInfos = nullptr;
    ma_uint32 playbackCount = 0;
    if (ma_context_get_devices(&context, &pPlaybackInfos, &playbackCount, nullptr, nullptr) == MA_SUCCESS) {
        for (ma_uint32 i = 0; i < playbackCount; ++i) {
            result.push_back(AudioDeviceInfo{
                pPlaybackInfos[i].name,
                i,
                pPlaybackInfos[i].isDefault != 0
            });
        }
    }
    ma_context_uninit(&context);
#endif
    return result;
}

double AudioEngine::estimatedLatencyMs() const noexcept {
    if (config_.sampleRate == 0) {
        return 0.0;
    }
    return (static_cast<double>(config_.bufferSize) / static_cast<double>(config_.sampleRate)) * 1000.0;
}

bool AudioEngine::initialize(std::uint32_t sampleRate, std::uint32_t channels) {
    AudioConfig cfg = config_;
    cfg.sampleRate = sampleRate;
    if (channels == 0) {
        status_ = AudioStatus::Error;
        lastError_ = "Numero de canais invalido.";
        return false;
    }
    return reconfigure(cfg);
}

bool AudioEngine::reconfigure(const AudioConfig& config) {
    shutdown();

    if (config.sampleRate == 0 || config.bufferSize == 0) {
        status_ = AudioStatus::Error;
        lastError_ = "Taxa de amostragem ou tamanho de buffer invalido.";
        return false;
    }

    if (config.backend == AudioBackend::Asio) {
        status_ = AudioStatus::Unavailable;
        lastError_ = "ASIO indisponivel: SDK ASIO proprietario nao integrado.";
        return false;
    }

    config_ = config;
    sampleRate_ = config.sampleRate;

#if defined(PROSOUND_HAVE_MINIAUDIO)
    ma_device_config maCfg = ma_device_config_init(ma_device_type_playback);
    maCfg.playback.format = ma_format_f32;
    maCfg.playback.channels = 2;
    maCfg.sampleRate = config.sampleRate;
    maCfg.periodSizeInFrames = config.bufferSize;
    maCfg.dataCallback = dataCallback;
    maCfg.pUserData = this;

    ma_device_id selectedId{};
    bool hasSelectedId = false;
    if (!config.useDefaultDevice) {
        ma_context context;
        if (ma_context_init(nullptr, 0, nullptr, &context) == MA_SUCCESS) {
            ma_device_info* pPlaybackInfos = nullptr;
            ma_uint32 playbackCount = 0;
            if (ma_context_get_devices(&context, &pPlaybackInfos, &playbackCount, nullptr, nullptr) == MA_SUCCESS &&
                config.deviceIndex < playbackCount) {
                selectedId = pPlaybackInfos[config.deviceIndex].id;
                hasSelectedId = true;
            }
            ma_context_uninit(&context);
        }
        if (hasSelectedId) {
            maCfg.playback.pDeviceID = &selectedId;
        }
    }

    const ma_result initRes = ma_device_init(nullptr, &maCfg, &impl_->device);
    if (initRes != MA_SUCCESS) {
        status_ = (initRes == MA_DEVICE_ALREADY_INITIALIZED || initRes == MA_BUSY)
            ? AudioStatus::Busy
            : AudioStatus::Error;
        lastError_ = "Falha ao inicializar dispositivo WASAPI.";
        return false;
    }
    impl_->deviceInit = true;

    if (ma_device_start(&impl_->device) != MA_SUCCESS) {
        ma_device_uninit(&impl_->device);
        impl_->deviceInit = false;
        status_ = AudioStatus::Error;
        lastError_ = "Falha ao iniciar stream WASAPI.";
        return false;
    }
    initialized_ = true;
    status_ = AudioStatus::Ready;
    lastError_.clear();
    return true;
#else
    status_ = AudioStatus::Unavailable;
    lastError_ = "Backend de audio nao compilado (modo stub).";
    return false;
#endif
}

void AudioEngine::shutdown() {
#if defined(PROSOUND_HAVE_MINIAUDIO)
    if (impl_ && impl_->deviceInit) {
        ma_device_uninit(&impl_->device);
        impl_->deviceInit = false;
    }
#endif
    initialized_ = false;
}

void AudioEngine::processAudio(float* outputBuffer, std::uint32_t frameCount, std::uint32_t channels) noexcept {
    totalFramesProcessed_.fetch_add(frameCount, std::memory_order_relaxed);
    if (!outputBuffer || frameCount == 0 || channels == 0) {
        return;
    }
    // Note: execution time is bounded under the assumption that the audio backend
    // respects the configured buffer size for frameCount and channels.

    // 1. Drain lock-free command queue (no allocations, no locks)
    core::AudioCommand cmd;
    while (core_.commandQueue().tryPop(cmd)) {
        switch (cmd.type) {
            case core::CommandType::Play:
                playing_ = true;
                break;
            case core::CommandType::Stop:
                playing_ = false;
                currentBar_ = 1;
                currentBeat_ = 1;
                sampleCounter_ = 0.0;
                break;
            case core::CommandType::SetVariation:
                activeVariation_ = static_cast<std::uint8_t>(cmd.param1);
                break;
            case core::CommandType::TriggerFill:
            case core::CommandType::SetChord:
                break;
        }
    }

    // 2. Output 440 Hz sine test tone if enabled, otherwise active sound source or silence
    auto& state = core_.sharedState();
    if (state.testToneEnabled.load(std::memory_order_relaxed) && sampleRate_ > 0) {
        constexpr double kTwoPi = 6.28318530717958647692;
        constexpr double kFreq = 440.0;
        const double phaseInc = kTwoPi * kFreq / static_cast<double>(sampleRate_);
        const float gain = 0.2f * state.masterVolume.load(std::memory_order_relaxed);
        for (std::uint32_t f = 0; f < frameCount; ++f) {
            const float sample = gain * static_cast<float>(std::sin(phase_));
            for (std::uint32_t c = 0; c < channels; ++c) {
                outputBuffer[f * channels + c] = sample;
            }
            phase_ += phaseInc;
            if (phase_ >= kTwoPi) {
                phase_ -= kTwoPi;
            }
        }
    } else if (ISoundSource* src = activeSource_.load(std::memory_order_acquire)) {
        phase_ = 0.0;
        src->renderAudio(outputBuffer, frameCount, channels);
        const float masterVol = state.masterVolume.load(std::memory_order_relaxed);
        const std::size_t totalSamples = static_cast<std::size_t>(frameCount) * channels;
        for (std::size_t i = 0; i < totalSamples; ++i) {
            outputBuffer[i] *= masterVol;
        }
    } else {
        phase_ = 0.0;
        std::memset(outputBuffer, 0, static_cast<std::size_t>(frameCount) * channels * sizeof(float));
    }

    // 3. Advance sample-accurate musical clock when playing
    if (playing_ && sampleRate_ > 0) {
        double bpm = state.bpm.load(std::memory_order_relaxed);
        if (!std::isfinite(bpm) || bpm <= 0.0) {
            bpm = 120.0; // Safe fallback to prevent division by zero or unbounded loop
        }
        const double samplesPerBeat = (60.0 / bpm) * static_cast<double>(sampleRate_);
        sampleCounter_ += static_cast<double>(frameCount);
        while (sampleCounter_ >= samplesPerBeat) {
            sampleCounter_ -= samplesPerBeat;
            ++currentBeat_;
            if (currentBeat_ > 4) {
                currentBeat_ = 1;
                ++currentBar_;
            }
        }
    }

    // 4. Publish telemetry to UI
    if (minFrames_ == 0 || frameCount < minFrames_) {
        minFrames_ = frameCount;
    }
    if (frameCount > maxFrames_) {
        maxFrames_ = frameCount;
    }
    state.lastFrameCount.store(frameCount, std::memory_order_relaxed);
    state.minFrameCount.store(minFrames_, std::memory_order_relaxed);
    state.maxFrameCount.store(maxFrames_, std::memory_order_relaxed);
    state.isPlaying.store(playing_, std::memory_order_relaxed);
    state.currentBar.store(currentBar_, std::memory_order_relaxed);
    state.currentBeat.store(currentBeat_, std::memory_order_relaxed);
    state.activeVariation.store(activeVariation_, std::memory_order_relaxed);
}

} // namespace prosound::audio
