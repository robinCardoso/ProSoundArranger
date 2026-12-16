#include "midi/MidiAuditLogger.hpp"
#include "midi/KorgIdentityVerifier.hpp"
#include "midi/MidiOutputManager.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>
#include <cassert>
#include <iostream>

using namespace prosound::midi;

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);

    QTemporaryDir tempDir;
    assert(tempDir.isValid());
    const QString logPath = tempDir.filePath(QStringLiteral("midi_audit.jsonl"));

    // 1. Bloqueio no MidiOutputManager + envio em Laboratory + Identity Request/Reply
    {
        MidiAuditLogger logger(logPath, 1024 * 1024);
        MidiOutputManager out;
        out.setAuditLogger(&logger);
        out.setOperationMode(OperationMode::LiveShow);

        // Draft SysEx bloqueado em LiveShow
        const std::vector<std::uint8_t> secretSysEx = {0xF0, 0x42, 0x30, 0x01, 0x7F, 0x12, 0x34, 0xF7};
        out.sendSysEx(secretSysEx, MappingTrustStatus::Draft);

        // Envio em Laboratory
        out.setOperationMode(OperationMode::Laboratory);
        out.sendSysEx(secretSysEx, MappingTrustStatus::Draft);

        // Identity Request / Reply
        KorgIdentityVerifier verifier([](const std::vector<std::uint8_t>&) {}, 50, 0);
        verifier.setAuditLogger(&logger);
        verifier.onPortOpened();
        const QByteArray korgReply("\xF0\x7E\x00\x06\x02\x42\x34\x02\x00\x00\x01\x00\x00\x00\xF7", 15);
        verifier.onSysExReceived(korgReply);

        QCoreApplication::processEvents();
        logger.flush();

        QFile f(logPath);
        assert(f.open(QIODevice::ReadOnly | QIODevice::Text));
        const QByteArray content = f.readAll();
        const QList<QByteArray> lines = content.split('\n');

        int validJsonLines = 0;
        bool foundBlocked = false;
        bool foundLab = false;
        bool foundReq = false;
        bool foundReply = false;

        for (const QByteArray& line : lines) {
            if (line.trimmed().isEmpty()) continue;
            QJsonParseError err{};
            const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
            assert(err.error == QJsonParseError::NoError && doc.isObject());
            ++validJsonLines;

            const QJsonObject obj = doc.object();
            assert(obj.contains(QStringLiteral("timestamp")));
            assert(obj.contains(QStringLiteral("action")));
            assert(obj.contains(QStringLiteral("detail")));
            assert(obj.contains(QStringLiteral("blocked")));
            assert(obj.contains(QStringLiteral("operationMode")));
            assert(obj.contains(QStringLiteral("trustStatus")));

            const QString action = obj.value(QStringLiteral("action")).toString();
            const QString detail = obj.value(QStringLiteral("detail")).toString();
            // SysEx completo (ex: "12 34" ou raw) não deve vazar no log
            assert(!detail.contains(QStringLiteral("1234")));

            if (action == QStringLiteral("MidiBlocked") && obj.value(QStringLiteral("blocked")).toBool()) {
                foundBlocked = true;
            }
            if (action == QStringLiteral("SysExSentLab") &&
                obj.value(QStringLiteral("operationMode")).toString() == QStringLiteral("Laboratory")) {
                foundLab = true;
            }
            if (action == QStringLiteral("IdentityRequestSent")) {
                foundReq = true;
            }
            if (action == QStringLiteral("IdentityReplyReceived")) {
                foundReply = true;
            }
        }

        assert(validJsonLines >= 4);
        assert(foundBlocked);
        assert(foundLab);
        assert(foundReq);
        assert(foundReply);
    }

    // 2. Rotação por limite de tamanho
    {
        const QString rotPath = tempDir.filePath(QStringLiteral("rot_audit.jsonl"));
        MidiAuditLogger rotLogger(rotPath, 150); // 150 bytes força rotação
        for (int i = 0; i < 6; ++i) {
            rotLogger.logEvent(QStringLiteral("TestAction"),
                               QStringLiteral("detail_%1").arg(i),
                               false, OperationMode::Laboratory, MappingTrustStatus::Draft);
        }
        QCoreApplication::processEvents();
        rotLogger.flush();

        assert(QFile::exists(rotPath));
        assert(QFile::exists(rotPath + QStringLiteral(".1")));
    }

    std::cout << "MidiAuditLoggerTests: ALL PASSED\n";
    return 0;
}
