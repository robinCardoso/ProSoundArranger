#include "audio/SoundBankManager.hpp"

#include <atomic>
#include <cmath>
#include <future>
#include <cassert>
#include <filesystem>
#include <iostream>
#include <thread>
#include <vector>

using namespace prosound::audio;
using namespace prosound::core;

int main() {
    SoundBankManager mgr(48000);
    assert(mgr.libraryCount() == 0);

    // Invalid path must fail cleanly
    assert(!mgr.addLibrary("invalid", "nonexistent_file.sf2", 1));
    assert(mgr.libraryCount() == 0);

    // Silence when empty
    std::vector<float> buf(256 * 2, 1.0f);
    mgr.renderAudio(buf.data(), 256, 2);
    for (float s : buf) {
        assert(s == 0.0f);
    }

    const std::string sf2Path = "sf2/OmegaGMGS2.sf2";
    if (std::filesystem::exists(sf2Path)) {
        assert(mgr.addLibrary("omega", sf2Path, 10));
        assert(mgr.addLibrary("sanfona", sf2Path, 20));
        assert(mgr.libraryCount() == 2);
        assert(mgr.activeLibraryId() == "omega");

        assert(mgr.setPriority("omega", 30));
        auto libs = mgr.listLibraries();
        assert(libs[0].priority == 30);

        assert(mgr.selectPatch("sanfona", MidiAddress{0, 0, 0}));
        assert(mgr.activeLibraryId() == "sanfona");

        mgr.noteOn(0, 60, 0.8f);
        mgr.renderAudio(buf.data(), 256, 2);
        mgr.noteOff(0, 60);

        assert(mgr.removeLibrary("omega"));
        assert(mgr.libraryCount() == 1);
        assert(!mgr.removeLibrary("omega"));
        assert(mgr.removeLibrary("sanfona"));
        assert(mgr.libraryCount() == 0);

        // Concurrency test: renderAudio() while adding/removing libraries
        std::promise<void> startedProm;
        auto startedFut = startedProm.get_future();
        std::atomic<bool> stopRender{false};
        std::atomic<int> renderIterations{0};
        std::atomic<bool> audioError{false};
        std::thread audioThread([&]() {
            std::vector<float> audioBuf(256 * 2, 0.0f);
            startedProm.set_value();
            while (!stopRender.load(std::memory_order_relaxed)) {
                mgr.renderAudio(audioBuf.data(), 256, 2);
                for (float s : audioBuf) {
                    if (!std::isfinite(s)) {
                        audioError.store(true, std::memory_order_relaxed);
                        break;
                    }
                }
                renderIterations.fetch_add(1, std::memory_order_relaxed);
            }
        });
        startedFut.wait();
        for (int i = 0; i < 5; ++i) {
            assert(mgr.addLibrary("concurrent", sf2Path, 10));
            mgr.noteOn(0, 60, 0.5f);
            assert(mgr.removeLibrary("concurrent"));
        }
        stopRender.store(true, std::memory_order_relaxed);
        audioThread.join();
        assert(renderIterations.load() > 0);
        assert(!audioError.load());
    }

    std::cout << "SoundBankManagerTests passed!\n";
    return 0;
}
