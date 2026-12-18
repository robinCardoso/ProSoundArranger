#include "midi/MidiActivityMonitor.hpp"

#include <chrono>

namespace prosound::midi {

MidiActivityMonitor::~MidiActivityMonitor() {
    stop();
}

void MidiActivityMonitor::start(TickCallback tick, int intervalMs) {
    stop();
    stop_.store(false, std::memory_order_release);
    thread_ = std::thread([this, cb = std::move(tick), intervalMs]() {
        while (!stop_.load(std::memory_order_acquire)) {
            if (cb) {
                cb();
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(intervalMs));
        }
    });
}

void MidiActivityMonitor::stop() {
    stop_.store(true, std::memory_order_release);
    if (thread_.joinable()) {
        thread_.join();
    }
}

} // namespace prosound::midi
