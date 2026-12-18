#pragma once

#include <QString>
#include <array>

namespace prosound::core {

struct KorgMemorySnapshot {
    struct VoiceSlot {
        bool valid{false};
        int kind{0}; // 0=none, 1=hardware (korgRouter), 2=library (SoundLibraryController)
        int msb{0};
        int lsb{0};
        int program{0};
        QString name;
        int volume{100};
        bool mute{false};
        bool solo{false};
        int octave{0};
    };

    bool valid{false};
    int bpm{120};
    int variation{0}; // 0..3 (MAIN A..D)
    std::array<int, 16> volumes{};
    std::array<bool, 16> mute{};
    std::array<bool, 16> solo{};
    bool bassInv{false};
    bool manualBass{false};
    bool syncStop{false};
    bool tempoLock{false};
    bool autoFill{false};
    QString stylePath;
    int styleIndex{0};
    std::array<VoiceSlot, 4> voices{}; // UP1, UP2, UP3, LOWER
};

/// Gerencia os 10 bancos x 10 slots de Registration Memory e sua persistência JSON.
class RegistrationMemoryController {
public:
    RegistrationMemoryController() = default;

    int currentBank() const noexcept { return currentBank_; }
    void setCurrentBank(int bank) noexcept;

    const KorgMemorySnapshot& slot(int bank, int slotIdx) const;
    void setSlot(int bank, int slotIdx, const KorgMemorySnapshot& snapshot);
    bool isSlotOccupied(int bank, int slotIdx) const noexcept;

    bool loadFromFile(const QString& filePath);
    bool saveToFile(const QString& filePath) const;

private:
    std::array<std::array<KorgMemorySnapshot, 10>, 10> banks_{};
    int currentBank_{0};
};

} // namespace prosound::core
