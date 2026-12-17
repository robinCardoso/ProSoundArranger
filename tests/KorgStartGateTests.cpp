// Contrato do gate de START do ritmo (Modo Simulacao x LiveShow x Korg).
#include "core/StyleStartGate.hpp"

#include <cassert>
#include <iostream>

using namespace prosound::core;

int main() {
    // Sem Korg + simulacao LIGADA (Laboratory) -> Simulate
    assert(decideStyleStart(true, false, false) == StyleStartDecision::Simulate);
    // Sem Korg + simulacao DESLIGADA -> BlockNoKorg
    assert(decideStyleStart(false, false, false) == StyleStartDecision::BlockNoKorg);
    // LiveShow TRAVA a simulacao (mesmo ligada) e sem Korg -> BlockNoKorg
    assert(decideStyleStart(true, true, false) == StyleStartDecision::BlockNoKorg);
    // Korg conectado -> Send (simulacao nao importa)
    assert(decideStyleStart(false, false, true) == StyleStartDecision::Send);
    assert(decideStyleStart(true, false, true) == StyleStartDecision::Send);
    assert(decideStyleStart(true, true, true) == StyleStartDecision::Send);

    std::cout << "KorgStartGateTests: ALL PASSED\n";
    return 0;
}
