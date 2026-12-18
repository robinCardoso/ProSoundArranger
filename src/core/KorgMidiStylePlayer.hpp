#pragma once

#include "core/KorgStyleModel.hpp"
#include "midi/MidiSecurityTypes.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>

namespace prosound::core {

/// Motor de clock e reprodução de ritmos KORG via MIDI Out puro (sem áudio local).
/// Usa thread dedicada de alta resolução (std::thread + steady_clock), fora da thread da UI.
class KorgMidiStylePlayer {
public:
    using MidiEventSender = std::function<void(int channel, std::uint8_t status,
                                               std::uint8_t data1, std::uint8_t data2,
                                               midi::MappingTrustStatus trustStatus)>;
    using PanicCallback = std::function<void()>;

    KorgMidiStylePlayer(MidiEventSender sender, PanicCallback panicCb);
    ~KorgMidiStylePlayer();

    void setDocument(const KorgStyleDocument& doc, midi::MappingTrustStatus trustStatus);
    void setBpm(int bpm) noexcept;
    int bpm() const noexcept { return bpm_.load(std::memory_order_relaxed); }

    void setChordRootSemitones(int root0To11) noexcept;
    /// Acorde detectado (para CV por ChordTable e transposicao NTT). valid=false = sem acorde.
    void setChord(int root0To11, int quality, int bass0To11, bool valid) noexcept;
    int activeVariation() const noexcept {
        return variationElement_.load(std::memory_order_relaxed);
    }
    void requestElement(KorgStyleElementId elem) noexcept;
    /// Troca de secao AO VIVO: VAR1..4 viram a variacao base; FILL/INTRO/BREAK/
    /// ENDING sao one-shot (aplicados na virada do compasso).
    void setActiveElement(KorgStyleElementId elem) noexcept;
    /// Troca IMEDIATA (player parado): aplica agora, sem esperar virada.
    void setActiveElementImmediate(KorgStyleElementId elem) noexcept;
    void setActiveCv(int cv) noexcept;
    /// Mixer de estilo (Fase 2): mute/volume por trilha (trackId 0..7: Drum=0, Perc=1, Bass=2, Acc1..5=3..7).
    /// Volume: 0..127 = valor fixo; -1 = usar o volume gravado no estilo (TrackConfig expression).
    void setTrackMute(int trackId, bool muted) noexcept;
    void setTrackVolume(int trackId, int volume) noexcept;
    /// Variantes por canal MIDI (9=Drum,10=Perc,8=Bass,11..15=Acc1..5), usadas pelo MIXER MIDI 16.
    bool setTrackMuteByChannel(int channel, bool muted) noexcept;
    bool setTrackVolumeByChannel(int channel, int volume) noexcept;
    /// MASTER (volume geral 0..1000 permille) e BALANCE lado STYLE (0..1000 permille).
    void setMasterGainPermille(int permille) noexcept;
    void setStyleBalanceGainPermille(int permille) noexcept;
    /// Fase 3: FADE IN/OUT (ramp de CC7 nas trilhas) e RESET ao compasso 1.
    void armFadeIn(int ms) noexcept;    // chamar antes de start(): comeca em volume 0 e sobe
    void startFadeOut(int ms) noexcept; // rampa para 0 e para o player ao terminar
    void cancelFade() noexcept;         // cancela o fade (volta ao volume cheio)
    void resetToBarStart() noexcept;    // volta ao inicio do compasso 1
    /// Fase 4: BASS INVERSION (baixo = nota mais grave do acorde) e MANUAL BASS
    /// (silencia a linha de baixo do estilo e toca o baixo manual na fundamental).
    void setBassInversion(bool enabled) noexcept {
        bassInversion_.store(enabled, std::memory_order_relaxed);
    }
    bool bassInversion() const noexcept { return bassInversion_.load(std::memory_order_relaxed); }
    void setManualBassEnabled(bool enabled) noexcept {
        manualBass_.store(enabled, std::memory_order_relaxed);
    }
    bool manualBassEnabled() const noexcept { return manualBass_.load(std::memory_order_relaxed); }
    KorgStyleElementId activeElement() const noexcept;

    /// ACCOMP ON/OFF. OFF = so Drums (canal 9); silencia Bass/Perc/Acc.
    void setAccompEnabled(bool enabled) noexcept {
        accompEnabled_.store(enabled, std::memory_order_relaxed);
    }
    bool accompEnabled() const noexcept {
        return accompEnabled_.load(std::memory_order_relaxed);
    }

    void start();
    void stop();
    bool isPlaying() const noexcept { return playing_.load(std::memory_order_relaxed); }

    int currentBar() const noexcept { return currentBar_.load(std::memory_order_relaxed); }
    int totalBars() const noexcept { return totalBars_.load(std::memory_order_relaxed); }
    int currentBeat() const noexcept { return currentBeat_.load(std::memory_order_relaxed); }
    int beatsPerBar() const noexcept { return beatsPerBar_.load(std::memory_order_relaxed); }

    /// Regra fixa: Drum / Percussion nunca transpõem; apenas Bass / Acc seguem o acorde.
    static int transposeNoteForTrack(int note, bool isDrumOrPerc, int chordRootSemitones) noexcept;

private:
    void runLoop();

    MidiEventSender sender_;
    PanicCallback panicCb_;

    std::mutex docMutex_;
    KorgStyleDocument doc_;
    midi::MappingTrustStatus trustStatus_{midi::MappingTrustStatus::Draft};

    std::atomic<bool> playing_{false};
    std::atomic<int> bpm_{120};
    std::atomic<int> chordRootSemitones_{0};
    std::atomic<int> chordRoot_{0};
    std::atomic<int> chordQuality_{0};
    std::atomic<int> chordBass_{-1};
    std::atomic<bool> chordValid_{false};
    std::atomic<int> activeElement_{static_cast<int>(KorgStyleElementId::Var1)};
    std::atomic<int> pendingElement_{-1};
    std::atomic<int> pendingCv_{-1};
    std::atomic<int> variationElement_{static_cast<int>(KorgStyleElementId::Var1)};
    std::array<std::atomic<int>, 8> activeChannel_{{-1, -1, -1, -1, -1, -1, -1, -1}};
    std::array<std::atomic<int>, 8> trackExpression_{{127, 127, 127, 127, 127, 127, 127, 127}};
    std::array<std::atomic<int>, 8> trackVolumeOverride_{{-1, -1, -1, -1, -1, -1, -1, -1}};
    std::array<std::atomic<bool>, 8> trackMuted_{};
    std::atomic<int> fadeGainPermille_{1000};
    std::atomic<int> masterGainPermille_{1000};
    std::atomic<int> styleBalanceGainPermille_{1000};
    std::atomic<int> fadeTarget_{1000};
    std::atomic<int> fadeDurationMs_{0};
    std::atomic<bool> resetRequested_{false};
    std::atomic<bool> bassInversion_{false};
    std::atomic<bool> manualBass_{false};
    void sendTrackVolume(int trackId) noexcept;
    int effectiveTrackVolume(int trackId) const noexcept;
    int scaledTrackVolume(int trackId) const noexcept;
    std::atomic<int> currentBar_{1};
    std::atomic<int> totalBars_{1};
    std::atomic<int> currentBeat_{1};
    std::atomic<int> beatsPerBar_{4};
    std::atomic<bool> accompEnabled_{true};

    std::thread worker_;
};

} // namespace prosound::core
