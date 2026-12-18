#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QVector>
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
    QString name; ///< "Drum"/"Perc"/"Bass"/"Acc1".."Acc5" (do mapeamento do arquivo)
    int msb{0};   ///< Bank Select MSB (CC0) do Track Config
    int lsb{0};   ///< Bank Select LSB (CC32) do Track Config
    int program{0}; ///< Program Change do Track Config
    int expression{127}; ///< Volume do Track Config (0..127) � enviado como CC7
    QList<KorgStyleMidiEvent> events;
};

/// Mapeamento do arquivo: qual trilha crua e qual acompanhamento Korg.
struct KorgCvTrackMapping {
    int trackType{0};
    int trackId{0}; ///< 0=Drum 1=Perc 2=Bass 3..7=Acc1..5
};

/// Uma Chord Variation: mapeamento + 8 trilhas materializadas (com MSB/LSB/PC).
struct KorgChordVariation {
    bool available{false};
    int trackBaseIndex{0};
    QList<KorgCvTrackMapping> mapping;
    QList<KorgStyleTrackData> tracks;
    int lengthTicks{0};
};

/// Tabela de acordes do elemento: entries[slot Korg] = indice do CV a usar.
struct KorgChordTable {
    int entryCount{0};
    int entries[24]{};
};

/// Config de uma trilha (TrackConfig do arquivo): usado para transposicao (NTT) e range.
struct KorgTrackConfig {
    int expression{0};
    int msb{0};
    int lsb{0};
    int program{0};
    int keyLo{0};
    int keyHi{127};
    int ntt{0}; ///< byte NTT (bits 5..7 = tipo; 1 = Fixed/sem transposicao)
};

/// Um dos 15 Style Elements (VAR1..4, INTRO1..3, FILL1..4, BREAK, ENDING1..3).
struct KorgStyleElement {
    KorgStyleElementId id{KorgStyleElementId::Var1};
    bool hasData{false};
    int cvWithDataMask{0};
    int numerator{4};
    int denominator{4};
    QList<int> cfgMsb;  ///< Track Config por trackId (0..7)
    QList<int> cfgLsb;
    QList<int> cfgProg;
    KorgChordTable chordTable;      ///< acorde -> indice de CV
    QVector<KorgTrackConfig> trackCfg; ///< 8 configs (Drum..Acc5)
    QVector<KorgChordVariation> cvs; ///< ate 6 (VAR) / 2 (demais)
    int lengthTicks{0};
};

struct KorgStyleDocument {
    QString name;
    int internalIndex{0};
    int tempoBpm{0}; ///< 0 = nÃ£o lido
    int numerator{4};
    int denominator{4};
    int lengthTicks{kKorgPpqn * 4}; ///< 1 compasso 4/4 padrÃ£o
    QList<KorgStyleTrackData> tracks; ///< Compat: VAR1/CV0 (8 trilhas nomeadas)
    QVector<KorgStyleElement> elements; ///< 15 elementos (P2.0/P2.1)
};

class KorgStyleBank {
public:
    bool loadFromFile(const QString& styFilePath);
    QList<KorgStyleSummary> styleSummaries() const;
    KorgStyleDocument parseStyleByIndex(int internalIndex) const;

    static QString formatElementsMask(std::uint16_t mask);

    // --- P-USB.6: acesso de leitura para o KorgStyleBankBuilder (sem escrita) ---
    const QByteArray& rawData() const { return rawData_; }
    const QList<KorgBankTocEntry>& tocEntries() const { return toc_; }
    int tocVersionMajor() const { return tocVerMajor_; }
    int tocVersionMinor() const { return tocVerMinor_; }
    /// Tamanho total (8 + size) do chunk raiz do estilo internalIndex; -1 se invalido.
    qint64 rawChunkSpan(int internalIndex) const;
    /// Bytes exatos do chunk raiz (header + payload) do estilo internalIndex; vazio se invalido.
    QByteArray rawChunk(int internalIndex) const;

private:
    QByteArray rawData_;
    QList<KorgBankTocEntry> toc_;
    QList<std::uint32_t> dataOffsets_; ///< offset do chunk raiz por entrada da TOC
    int tocVerMajor_{0};
    int tocVerMinor_{0};
};

} // namespace prosound::core
