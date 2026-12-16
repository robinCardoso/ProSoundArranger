#include "MidiFirewall.hpp"

#include <memory>

namespace prosound::midi {

namespace {

bool setReason(std::string* out, const char* msg) {
    if (out) {
        *out = msg;
    }
    return false;
}

} // namespace

MidiFirewall::MidiFirewall(std::size_t maxSysExSize)
    : maxSysExSize_(maxSysExSize) {}

bool MidiFirewall::canSend(const MidiCommandContext& ctx, std::string* rejectReason) const {
    // Trust (Draft/Verified/Deprecated) vale SOMENTE para SysEx / comandos criticos.
    // Notas, CC, Program Change, Pitch Bend etc. NUNCA sao bloqueados por trust.
    if (ctx.isSysEx) {
        if (ctx.trustStatus == MappingTrustStatus::Deprecated) {
            return setReason(rejectReason, "SysEx Deprecated bloqueado por seguranca.");
        }
        if (ctx.operationMode == OperationMode::LiveShow &&
            ctx.trustStatus == MappingTrustStatus::Draft) {
            return setReason(rejectReason, "SysEx Draft bloqueado no modo LiveShow.");
        }
        return validateSysEx(ctx.rawBytes, rejectReason);
    }

    if (ctx.channel < 0 || ctx.channel > 15) {
        return setReason(rejectReason, "Canal MIDI fora do intervalo valido (0..15).");
    }

    if (channelRole(ctx.channel) == KorgPaChannelRole::Unassigned) {
        return setReason(rejectReason, "Canal MIDI nao atribuido na topologia KORG Pa.");
    }

    return true;
}

bool MidiFirewall::validateSysEx(const std::vector<std::uint8_t>& bytes,
                                 std::string* rejectReason) const {
    if (bytes.size() < 2) {
        return setReason(rejectReason, "SysEx muito curto (minimo F0 ... F7).");
    }
    if (bytes.size() > maxSysExSize_) {
        return setReason(rejectReason, "SysEx excede o tamanho maximo configurado.");
    }
    if (bytes.front() != 0xF0) {
        return setReason(rejectReason, "SysEx invalido: nao inicia com 0xF0.");
    }
    if (bytes.back() != 0xF7) {
        return setReason(rejectReason, "SysEx invalido: nao termina com 0xF7.");
    }

    for (std::size_t i = 1; i + 1 < bytes.size(); ++i) {
        if (bytes[i] == 0xF0) {
            return setReason(rejectReason, "SysEx invalido: 0xF0 encontrado no meio da mensagem.");
        }
        if (bytes[i] >= 0x80) {
            return setReason(rejectReason, "SysEx invalido: byte de status >= 0x80 no payload.");
        }
    }

    return true;
}

MidiFirewall::PortQueue& MidiFirewall::getOrCreatePortQueue(const std::string& portName) {
    std::lock_guard<std::mutex> mapLock(queuesMapMutex_);
    auto& ptr = portQueues_[portName];
    if (!ptr) {
        ptr = std::make_unique<PortQueue>();
    }
    return *ptr;
}

bool MidiFirewall::enqueueAndDrainSysEx(
    const std::string& portName,
    const std::vector<std::uint8_t>& bytes,
    const std::function<void(const std::vector<std::uint8_t>&)>& sender,
    std::string* rejectReason) {
    if (!validateSysEx(bytes, rejectReason)) {
        return false;
    }
    if (!sender) {
        return setReason(rejectReason, "Callback de envio nulo.");
    }

    PortQueue& queue = getOrCreatePortQueue(portName);
    std::unique_lock<std::mutex> lock(queue.mutex);
    queue.pending.push_back(bytes);

    if (queue.draining) {
        return true;
    }

    queue.draining = true;
    while (!queue.pending.empty()) {
        auto next = std::move(queue.pending.front());
        queue.pending.pop_front();
        lock.unlock();
        sender(next);
        lock.lock();
    }
    queue.draining = false;
    return true;
}

KorgPaChannelRole MidiFirewall::channelRole(int channel) noexcept {
    // Tabela provisoria — validar com teclado real (KORG Pa700/Pa4X).
    // Nao usar para bloquear envios criticos antes da validacao em hardware.
    switch (channel) {
        case 0:  return KorgPaChannelRole::Upper1;
        case 1:  return KorgPaChannelRole::Upper2;
        case 2:  return KorgPaChannelRole::Upper3;
        case 3:  return KorgPaChannelRole::Lower;
        case 4:  return KorgPaChannelRole::Bass;
        case 5:  return KorgPaChannelRole::Drum;
        case 6:  return KorgPaChannelRole::Percussion;
        case 7:  return KorgPaChannelRole::Accomp1;
        case 8:  return KorgPaChannelRole::Accomp2;
        case 9:  return KorgPaChannelRole::Accomp3;
        case 10: return KorgPaChannelRole::Accomp4;
        case 11: return KorgPaChannelRole::Accomp5;
        case 15: return KorgPaChannelRole::Control;
        default: return KorgPaChannelRole::Unassigned;
    }
}

DeviceVerificationState MidiFirewall::parseIdentityReply(const std::vector<std::uint8_t>& sysex) noexcept {
    // Universal Non-Realtime Identity Reply:
    // F0 7E <dev> 06 02 <mfg> <fam_lsb> <fam_msb> <model_lsb> <model_msb> <ver...> F7
    if (sysex.size() < 11) {
        return DeviceVerificationState::PortOpenUnverified;
    }
    if (sysex.front() != 0xF0 || sysex.back() != 0xF7) {
        return DeviceVerificationState::PortOpenUnverified;
    }
    if (sysex[1] != 0x7E || sysex[3] != 0x06 || sysex[4] != 0x02) {
        return DeviceVerificationState::PortOpenUnverified;
    }

    const std::uint8_t manufacturerId = sysex[5];
    if (manufacturerId != 0x42) { // 0x42 = KORG
        return DeviceVerificationState::PortOpenUnverified;
    }

    // Family/Model Codes especificos (Pa700/Pa4X) ainda nao confirmados com teclado real:
    // aceita 0x42 + Identity Reply valida como VerifiedKorgGeneric.
    return DeviceVerificationState::VerifiedKorgGeneric;
}

} // namespace prosound::midi
