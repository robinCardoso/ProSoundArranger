#include "midi/KorgIdentityVerifier.hpp"

#include <QCoreApplication>
#include <QTest>
#include <cassert>
#include <iostream>
#include <vector>

using namespace prosound::midi;

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);

    // 1. Identity Request enviado ao abrir porta + resposta KORG válida
    {
        std::vector<std::vector<std::uint8_t>> sent;
        KorgIdentityVerifier verifier([&](const std::vector<std::uint8_t>& msg) {
            sent.push_back(msg);
        }, 50, 1);

        assert(verifier.state() == DeviceVerificationState::Disconnected);

        int signalCount = 0;
        QObject::connect(&verifier, &KorgIdentityVerifier::verificationChanged,
                         [&](DeviceVerificationState) { ++signalCount; });

        verifier.onPortOpened();
        assert(verifier.state() == DeviceVerificationState::PortOpenUnverified);
        assert(sent.size() == 1);
        const std::vector<std::uint8_t> expectedReq = {0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7};
        assert(sent[0] == expectedReq);

        // Resposta com fabricante diferente (0x43 = Yamaha) é rejeitada
        const QByteArray yamahaReply("\xF0\x7E\x00\x06\x02\x43\x34\x02\x00\x00\x01\x00\x00\x00\xF7", 15);
        verifier.onSysExReceived(yamahaReply);
        assert(verifier.state() == DeviceVerificationState::PortOpenUnverified);

        // Resposta KORG (0x42) é reconhecida
        const QByteArray korgReply("\xF0\x7E\x00\x06\x02\x42\x34\x02\x00\x00\x01\x00\x00\x00\xF7", 15);
        verifier.onSysExReceived(korgReply);
        assert(verifier.state() == DeviceVerificationState::VerifiedKorgGeneric);
        assert(signalCount == 2); // PortOpenUnverified -> VerifiedKorgGeneric

        verifier.onPortClosed();
        assert(verifier.state() == DeviceVerificationState::Disconnected);
    }

    // 2. Sem resposta após timeout + retry limitado (sem floodar MIDI)
    {
        std::vector<std::vector<std::uint8_t>> sent;
        KorgIdentityVerifier verifier([&](const std::vector<std::uint8_t>& msg) {
            sent.push_back(msg);
        }, 30, 1);

        verifier.onPortOpened();
        assert(sent.size() == 1);

        QTest::qWait(120); // Aguarda timeout + 1 retry
        assert(sent.size() == 2); // 1 inicial + 1 retry = 2 (não flooda)
        assert(verifier.state() == DeviceVerificationState::PortOpenUnverified);
    }

    std::cout << "KorgIdentityVerifierTests: ALL PASSED\n";
    return 0;
}
