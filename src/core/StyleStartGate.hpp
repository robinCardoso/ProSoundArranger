#pragma once

namespace prosound::core {

/// Decisao do START do ritmo quando o teclado KORG pode nao estar conectado.
///  - Send        : Korg conectado -> envia MIDI normal.
///  - Simulate    : sem Korg + Modo Simulacao ligado (so em Laboratory) ->
///                  roda o relogio e LOGA o que sairia (sem audio, sem SysEx).
///  - BlockNoKorg : sem Korg e sem simulacao -> bloqueia ("Conecte o Korg").
enum class StyleStartDecision { Send, Simulate, BlockNoKorg };

/// Em LiveShow a simulacao e sempre tratada como DESLIGADA (trava).
inline StyleStartDecision decideStyleStart(bool simulateEnabled, bool liveShow,
                                           bool korgConnected) {
    if (liveShow) {
        simulateEnabled = false;
    }
    if (korgConnected) {
        return StyleStartDecision::Send;
    }
    return simulateEnabled ? StyleStartDecision::Simulate
                           : StyleStartDecision::BlockNoKorg;
}

} // namespace prosound::core
