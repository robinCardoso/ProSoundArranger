#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <cstdint>

namespace prosound::core {

inline constexpr int kKorgPpqn = 384;

enum class KorgStyleElementId : int {
    Var1 = 0, Var2 = 1, Var3 = 2, Var4 = 3,
    Intro1 = 4, Intro2 = 5,
    Fill1 = 6, Fill2 = 7,
    Ending1 = 8, Ending2 = 9,
    Break = 10,
    Intro3 = 11,
    Ending3 = 12,
    Fill3 = 13, Fill4 = 14
};

struct KorgBankTocEntry {
    QString name;
    std::uint8_t objectType{0}; ///< 2 = Style, 7 = STS
    std::uint8_t bank{0};
    std::uint8_t pos{0};
    std::uint32_t dataOffset{0};
};

struct KorgStyleSummary {
    QString name;
    int internalIndex{0};
    int tempoBpm{0}; ///< 0 = não lido
    std::uint16_t elementsMask{0};
    QString variationsSummary;
};

struct KorgStyleMidiEvent {
    std::uint32_t tick{0};
    std::uint8_t status{0}; ///< 0x90 NoteOn, 0x80 NoteOff, 0xB0 CC, 0xC0 PC
    std::uint8_t data1{0};
    std::uint8_t data2{0};
};

struct KorgStyleTrackData {
    int midiChannel{8}; ///< 8..15 (Bass=8, Drum=9, Perc=10, Acc1..5=11..15)
    bool isDrumOrPerc{false};
    QList<KorgStyleMidiEvent> events;
};

struct KorgStyleDocument {
    QString name;
    int internalIndex{0};
    int tempoBpm{0}; ///< 0 = não lido
    int numerator{4};
    int denominator{4};
    int lengthTicks{kKorgPpqn * 4}; ///< 1 compasso 4/4 padrão
    QList<KorgStyleTrackData> tracks;
};

class KorgStyleBank {
public:
    bool loadFromFile(const QString& styFilePath);
    QList<KorgStyleSummary> styleSummaries() const;
    KorgStyleDocument parseStyleByIndex(int internalIndex) const;

    static QString formatElementsMask(std::uint16_t mask);

private:
    QByteArray rawData_;
    QList<KorgBankTocEntry> toc_;
    QList<std::uint32_t> dataOffsets_; ///< offset do chunk raiz por entrada da TOC
    int tocVerMajor_{0};
    int tocVerMinor_{0};
};

} // namespace prosound::core
