#pragma once

#include <atomic>
#include <functional>
#include <thread>

namespace prosound::midi {

/// Gerencia a thread de background de agendamento/atividade MIDI de forma
/// thread-safe, garantindo parada limpa (stop + join) no destrutor.
class MidiActivityMonitor {
public:
    using TickCallback = std::function<void()>;

    MidiActivityMonitor() = default;
    ~MidiActivityMonitor();

    MidiActivityMonitor(const MidiActivityMonitor&) = delete;
    MidiActivityMonitor& operator=(const MidiActivityMonitor&) = delete;

    void start(TickCallback tick, int intervalMs = 2);
    void stop();
    bool isRunning() const noexcept { return thread_.joinable() && !stop_.load(std::memory_order_acquire); }

private:
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

} // namespace prosound::midi
