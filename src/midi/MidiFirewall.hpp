#pragma once

#include "MidiSecurityTypes.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace prosound::midi {

/// Gatekeeper isolado para validação de segurança MIDI (Etapa 1).
/// Não altera estado de áudio, não faz remap/fallback e não toca em RtMidiOut diretamente.
class MidiFirewall {
public:
    explicit MidiFirewall(std::size_t maxSysExSize = 1024);

    void setMaxSysExSize(std::size_t maxBytes) noexcept { maxSysExSize_ = maxBytes; }
    std::size_t maxSysExSize() const noexcept { return maxSysExSize_; }

    /// Valida se o comando pode ser enviado conforme modo de operação, status de confiança,
    /// topologia de canal e regras de SysEx.
    bool canSend(const MidiCommandContext& ctx, std::string* rejectReason = nullptr) const;

    /// Valida estritamente um buffer SysEx:
    /// - Não vazio, tamanho <= maxSysExSize_
    /// - Primeiro byte == 0xF0, último byte == 0xF7
    /// - Nenhum 0xF0 no meio e nenhum byte de dados >= 0x80 no payload
    bool validateSysEx(const std::vector<std::uint8_t>& bytes,
                       std::string* rejectReason = nullptr) const;

    /// Enfileira um SysEx na fila serializada da porta e drena de forma atômica por porta,
    /// garantindo que dois SysEx nunca se intercalem na mesma porta.
    bool enqueueAndDrainSysEx(
        const std::string& portName,
        const std::vector<std::uint8_t>& bytes,
        const std::function<void(const std::vector<std::uint8_t>&)>& sender,
        std::string* rejectReason = nullptr);

    /// Retorna o papel padrão do canal MIDI (0..15) na topologia KORG Pa700/Pa4X.
    static KorgPaChannelRole channelRole(int channel) noexcept;

    /// Analisa um Universal Non-Realtime Identity Reply (F0 7E <dev> 06 02 ... F7)
    /// validando fabricante KORG (0x42) e distinguindo Pa700 vs Pa4X.
    static DeviceVerificationState parseIdentityReply(const std::vector<std::uint8_t>& sysex) noexcept;

private:
    std::size_t maxSysExSize_ = 1024;

    struct PortQueue {
        std::mutex mutex;
        std::deque<std::vector<std::uint8_t>> pending;
        bool draining = false;
    };

    mutable std::mutex queuesMapMutex_;
    std::unordered_map<std::string, std::unique_ptr<PortQueue>> portQueues_;

    PortQueue& getOrCreatePortQueue(const std::string& portName);
};

} // namespace prosound::midi
