#include "audio/AudioEngine.hpp"
#include "core/ArrangerCore.hpp"

#include <cassert>
#include <iostream>

using namespace prosound;

int main() {
    core::ArrangerCore core;
    audio::AudioEngine engine(core);

    // 1. ASIO is not redistributed; must report unsupported and enumerate empty
    assert(!engine.isBackendSupported(audio::AudioBackend::Asio));
    assert(engine.enumerateDevices(audio::AudioBackend::Asio).empty());

    audio::AudioConfig asioCfg;
    asioCfg.backend = audio::AudioBackend::Asio;
    assert(!engine.reconfigure(asioCfg));
    assert(engine.status() == audio::AudioStatus::Unavailable);

    // 2. Invalid configuration (zero sample rate or zero buffer size)
    audio::AudioConfig badCfg;
    badCfg.sampleRate = 0;
    badCfg.bufferSize = 512;
    assert(!engine.reconfigure(badCfg));
    assert(engine.status() == audio::AudioStatus::Error);

    badCfg.sampleRate = 48000;
    badCfg.bufferSize = 0;
    assert(!engine.reconfigure(badCfg));
    assert(engine.status() == audio::AudioStatus::Error);

    // 3. Safe shutdown when uninitialized
    engine.shutdown();
    assert(!engine.isInitialized());

    // 4. Latency estimation check
    audio::AudioConfig validCfg;
    validCfg.backend = audio::AudioBackend::Wasapi;
    validCfg.sampleRate = 48000;
    validCfg.bufferSize = 480;
    engine.reconfigure(validCfg);
    const double lat = engine.estimatedLatencyMs();
    assert(lat > 9.9 && lat < 10.1);
    engine.shutdown();

    std::cout << "All AudioBackendTests passed!" << std::endl;
    return 0;
}
