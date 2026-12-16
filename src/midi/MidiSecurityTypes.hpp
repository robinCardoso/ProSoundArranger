#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace prosound::midi {

/// Status de confiança de um mapeamento ou comando MIDI.
/// Todo mapeamento sem status explícito assume Draft por padrão.
enum class MappingTrustStatus {
    Draft,      ///< Em teste/descoberta: bloqueado em LiveShow.
    Verified,   ///< Validado manualmente após evidência: liberado em LiveShow.
    Deprecated  ///< Obsoleto: bloqueado por segurança.
};

/// Modo de operação global do controlador MIDI.
enum class OperationMode {
    Laboratory, ///< Permite comandos Draft para testes e captura de evidências.
    LiveShow    ///< Bloqueia estritamente comandos Draft e Deprecated.
};

/// Estado de verificação de identidade do hardware conectado.
enum class DeviceVerificationState {
    Disconnected,
    PortOpenUnverified,
    VerifiedKorgGeneric, ///< Fabricante 0x42 (KORG) confirmado; modelo exato aguarda validação com teclado real.
    VerifiedKorgPa700,
    VerifiedKorgPa4X
};

/// Papéis de canal MIDI na topologia padrão KORG série Pa (Pa700 / Pa4X).
enum class KorgPaChannelRole {
    Upper1,
    Upper2,
    Upper3,
    Lower,
    Bass,
    Drum,
    Percussion,
    Accomp1,
    Accomp2,
    Accomp3,
    Accomp4,
    Accomp5,
    Control,
    Unassigned
};

/// Contexto de validação de uma mensagem MIDI antes do envio.
struct MidiCommandContext {
    std::string portName;
    int channel = -1; ///< 0..15 para mensagens de canal; -1 para SysEx/System.
    bool isSysEx = false;
    std::vector<std::uint8_t> rawBytes;
    MappingTrustStatus trustStatus = MappingTrustStatus::Draft;
    OperationMode operationMode = OperationMode::LiveShow;
};

} // namespace prosound::midi
