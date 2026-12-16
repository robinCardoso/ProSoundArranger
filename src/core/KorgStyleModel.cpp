#include "KorgStyleModel.hpp"

#include <QFile>
#include <QStringList>

namespace prosound::core {

QString KorgStyleBank::formatElementsMask(std::uint16_t mask) {
    if (mask == 0) {
        return QStringLiteral("não lidas");
    }
    QStringList parts;
    auto has = [mask](int bit) { return (mask & (1u << bit)) != 0; };

    QStringList intros;
    if (has(4)) intros << QStringLiteral("1");
    if (has(5)) intros << QStringLiteral("2");
    if (has(11)) intros << QStringLiteral("3");
    if (!intros.isEmpty()) parts << QStringLiteral("Intro %1").arg(intros.join(','));

    QStringList vars;
    for (int v = 0; v < 4; ++v) {
        if (has(v)) vars << QString::number(v + 1);
    }
    if (!vars.isEmpty()) parts << QStringLiteral("Var %1").arg(vars.join(','));

    QStringList fills;
    if (has(6)) fills << QStringLiteral("1");
    if (has(7)) fills << QStringLiteral("2");
    if (has(13)) fills << QStringLiteral("3");
    if (has(14)) fills << QStringLiteral("4");
    if (!fills.isEmpty()) parts << QStringLiteral("Fill %1").arg(fills.join(','));

    if (has(10)) parts << QStringLiteral("Break");

    QStringList ends;
    if (has(8)) ends << QStringLiteral("1");
    if (has(9)) ends << QStringLiteral("2");
    if (has(12)) ends << QStringLiteral("3");
    if (!ends.isEmpty()) parts << QStringLiteral("End %1").arg(ends.join(','));

    return parts.isEmpty() ? QStringLiteral("não lidas") : parts.join(QStringLiteral(", "));
}

bool KorgStyleBank::loadFromFile(const QString& styFilePath) {
    toc_.clear();
    rawData_.clear();

    QFile f(styFilePath);
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    rawData_ = f.readAll();

    const int korfIdx = rawData_.indexOf("KORF");
    if (korfIdx < 0 || korfIdx + 13 + 24 > rawData_.size()) {
        return false;
    }

    int pos = korfIdx + 13;
    for (int i = 0; i < 64 && pos + 24 <= rawData_.size(); ++i, pos += 24) {
        const QByteArray nameBytes = rawData_.mid(pos, 16);
        const int nul = nameBytes.indexOf('\0');
        const QByteArray trimmed = (nul >= 0) ? nameBytes.left(nul) : nameBytes;
        const QString name = QString::fromLatin1(trimmed).trimmed();
        if (name.isEmpty()) {
            break;
        }
        bool printable = true;
        for (QChar ch : name) {
            if (ch.unicode() < 32 || ch.unicode() > 126) {
                printable = false;
                break;
            }
        }
        if (!printable) {
            break;
        }

        KorgBankTocEntry entry;
        entry.name = name;
        entry.objectType = static_cast<std::uint8_t>(rawData_[pos + 18]);
        entry.bank = static_cast<std::uint8_t>(rawData_[pos + 19]);
        entry.pos = static_cast<std::uint8_t>(rawData_[pos + 20]);
        toc_.append(entry);
    }

    return !toc_.isEmpty();
}

QList<KorgStyleSummary> KorgStyleBank::styleSummaries() const {
    QList<KorgStyleSummary> result;
    for (int i = 0; i < toc_.size(); ++i) {
        const auto& e = toc_[i];
        if (e.objectType != 2 && e.objectType != 0) {
            continue;
        }
        KorgStyleSummary s;
        s.name = e.name;
        s.internalIndex = i;
        s.tempoBpm = 0;
        s.elementsMask = 0;
        s.variationsSummary = formatElementsMask(s.elementsMask);
        result.append(s);
    }
    return result;
}

} // namespace prosound::core

namespace prosound::core {

KorgStyleDocument KorgStyleBank::parseStyleByIndex(int internalIndex) const {
    KorgStyleDocument doc;
    doc.internalIndex = internalIndex;
    if (internalIndex >= 0 && internalIndex < toc_.size()) {
        doc.name = toc_[internalIndex].name;
    }
    doc.tempoBpm = 0; // Não inventa BPM se não houver evento 0x51
    // Busca evento MIDI Meta Tempo (FF 51 03 <t1> <t2> <t3>) no payload
    for (int i = 0; i + 5 < rawData_.size(); ++i) {
        if (static_cast<std::uint8_t>(rawData_[i]) == 0xFF &&
            static_cast<std::uint8_t>(rawData_[i + 1]) == 0x51 &&
            static_cast<std::uint8_t>(rawData_[i + 2]) == 0x03) {
            const std::uint32_t us =
                (static_cast<std::uint32_t>(static_cast<std::uint8_t>(rawData_[i + 3])) << 16) |
                (static_cast<std::uint32_t>(static_cast<std::uint8_t>(rawData_[i + 4])) << 8) |
                static_cast<std::uint32_t>(static_cast<std::uint8_t>(rawData_[i + 5]));
            if (us >= 200'000 && us <= 2'000'000) {
                doc.tempoBpm = static_cast<int>(60'000'000u / us);
                break;
            }
        }
    }
    doc.numerator = 4;
    doc.denominator = 4;
    doc.lengthTicks = kKorgPpqn * 4;
    return doc;
}

} // namespace prosound::core
