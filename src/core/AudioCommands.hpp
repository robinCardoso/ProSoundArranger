#pragma once

#include <atomic>
#include <cstdint>

namespace prosound::core {

enum class CommandType : std::uint8_t {
    Play = 0,
    Stop,
    SetVariation,
    TriggerFill,
    SetChord
};

struct AudioCommand {
    CommandType type{CommandType::Stop};
    std::int32_t param1{0}; // e.g., variation index (0..3) or chord root
    std::int32_t param2{0}; // e.g., chord quality
};

/// Shared atomic parameters (UI -> Audio) and telemetry (Audio -> UI).
struct SharedAudioState {
    // UI -> Audio (continuous / latest-value parameters)
    std::atomic<double> bpm{120.0};
    std::atomic<float> masterVolume{0.8f};
    std::atomic<bool> testToneEnabled{false};

    // Audio -> UI (telemetry)
    std::atomic<bool> isPlaying{false};
    std::atomic<std::uint32_t> currentBar{1};
    std::atomic<std::uint32_t> currentBeat{1};
    std::atomic<std::uint8_t> activeVariation{0};
    std::atomic<std::uint32_t> lastFrameCount{0};
    std::atomic<std::uint32_t> minFrameCount{0};
    std::atomic<std::uint32_t> maxFrameCount{0};
    std::atomic<std::uint64_t> xrunCount{0};
    std::atomic<std::uint64_t> droppedCommands{0};
};

static_assert(std::atomic<double>::is_always_lock_free, "double atomic must be always lock-free");
static_assert(std::atomic<float>::is_always_lock_free, "float atomic must be always lock-free");
static_assert(std::atomic<bool>::is_always_lock_free, "bool atomic must be always lock-free");
static_assert(std::atomic<std::uint32_t>::is_always_lock_free, "uint32_t atomic must be always lock-free");
static_assert(std::atomic<std::uint8_t>::is_always_lock_free, "uint8_t atomic must be always lock-free");
static_assert(std::atomic<std::uint64_t>::is_always_lock_free, "uint64_t atomic must be always lock-free");

} // namespace prosound::core
