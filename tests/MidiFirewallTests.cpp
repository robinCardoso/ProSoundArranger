#include "midi/MidiFirewall.hpp"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

using namespace prosound::midi;

int main() {
    MidiFirewall fw(64);
    std::string reason;

    // 1. Mapeamento sem status assume Draft
    {
        MidiCommandContext ctx;
        assert(ctx.trustStatus == MappingTrustStatus::Draft);
    }

    // 2. Nota/CC Draft NAO e bloqueada por trust (so SysEx e critico)
    {
        MidiCommandContext ctx;
        ctx.channel = 0; // Upper1
        ctx.trustStatus = MappingTrustStatus::Draft;
        ctx.operationMode = OperationMode::LiveShow;
        reason.clear();
        assert(fw.canSend(ctx, &reason));
        assert(reason.empty());
    }

    // 2b. SysEx Draft em LiveShow e bloqueado
    {
        MidiCommandContext ctx;
        ctx.isSysEx = true;
        ctx.trustStatus = MappingTrustStatus::Draft;
        ctx.operationMode = OperationMode::LiveShow;
        ctx.rawBytes = {0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7};
        reason.clear();
        assert(!fw.canSend(ctx, &reason));
        assert(!reason.empty());
    }

    // 3. Nota Draft liberada em Laboratory
    {
        MidiCommandContext ctx;
        ctx.channel = 0; // Upper1
        ctx.trustStatus = MappingTrustStatus::Draft;
        ctx.operationMode = OperationMode::Laboratory;
        reason.clear();
        assert(fw.canSend(ctx, &reason));
        assert(reason.empty());
    }

    // 4. Verified liberado em LiveShow
    {
        MidiCommandContext ctx;
        ctx.channel = 3; // Lower
        ctx.trustStatus = MappingTrustStatus::Verified;
        ctx.operationMode = OperationMode::LiveShow;
        assert(fw.canSend(ctx, &reason));
    }

    // 5. SysEx sem F7 rejeitado
    {
        std::vector<std::uint8_t> badSysEx = {0xF0, 0x42, 0x30, 0x00};
        assert(!fw.validateSysEx(badSysEx, &reason));
    }

    // 6. SysEx com F0 no meio rejeitado
    {
        std::vector<std::uint8_t> badSysEx = {0xF0, 0x42, 0xF0, 0x30, 0xF7};
        assert(!fw.validateSysEx(badSysEx, &reason));
    }

    // 7. SysEx acima do tamanho máximo rejeitado
    {
        std::vector<std::uint8_t> bigSysEx(65, 0x01);
        bigSysEx.front() = 0xF0;
        bigSysEx.back() = 0xF7;
        assert(!fw.validateSysEx(bigSysEx, &reason));
    }

    // 8. 2 SysEx não se intercalam na fila (enfileiramento reentrante na mesma porta)
    {
        std::vector<std::vector<std::uint8_t>> sentOrder;
        const std::vector<std::uint8_t> sysex1 = {0xF0, 0x42, 0x30, 0x01, 0xF7};
        const std::vector<std::uint8_t> sysex2 = {0xF0, 0x42, 0x30, 0x02, 0xF7};

        bool nestedEnqueued = false;
        assert(fw.enqueueAndDrainSysEx("KORG_PA_OUT", sysex1, [&](const std::vector<std::uint8_t>& msg) {
            sentOrder.push_back(msg);
            if (!nestedEnqueued) {
                nestedEnqueued = true;
                assert(fw.enqueueAndDrainSysEx("KORG_PA_OUT", sysex2, [&](const std::vector<std::uint8_t>&) {
                    // Nunca deve ser chamado fora de ordem/intercalado
                    assert(false);
                }));
            }
        }));

        assert(sentOrder.size() == 2);
        assert(sentOrder[0] == sysex1);
        assert(sentOrder[1] == sysex2);
    }

    // 9. Tabela de canais KORG Pa700/Pa4X
    assert(MidiFirewall::channelRole(0) == KorgPaChannelRole::Upper1);
    assert(MidiFirewall::channelRole(3) == KorgPaChannelRole::Lower);
    assert(MidiFirewall::channelRole(15) == KorgPaChannelRole::Control);
    assert(MidiFirewall::channelRole(12) == KorgPaChannelRole::Unassigned);

    // 10. Identity Reply: 0x42 + Pa700 vs Pa4X
    {
        const std::vector<std::uint8_t> korgReply = {
            0xF0, 0x7E, 0x00, 0x06, 0x02, 0x42, 0x34, 0x02, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0xF7
        };
        assert(MidiFirewall::parseIdentityReply(korgReply) == DeviceVerificationState::VerifiedKorgGeneric);

        const std::vector<std::uint8_t> nonKorgReply = {
            0xF0, 0x7E, 0x00, 0x06, 0x02, 0x43, 0x34, 0x02, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0xF7
        };
        assert(MidiFirewall::parseIdentityReply(nonKorgReply) == DeviceVerificationState::PortOpenUnverified);
    }

    std::cout << "MidiFirewallTests: ALL PASSED\n";
    return 0;
}
