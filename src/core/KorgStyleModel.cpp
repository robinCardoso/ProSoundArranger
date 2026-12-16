#include "KorgStyleModel.hpp"

#include <QFile>
#include <QHash>
#include <QStringList>

#include <algorithm>
#include <cmath>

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
    doc.tempoBpm = 0;

    const int mthd = rawData_.indexOf("MThd");
    if (mthd < 0 || mthd + 14 > rawData_.size()) {
        return doc; // sem SMF interno -> documento vazio (nao inventa dados)
    }
    const int ntracks = (static_cast<std::uint8_t>(rawData_[mthd + 10]) << 8) |
                        static_cast<std::uint8_t>(rawData_[mthd + 11]);
    const int division = (static_cast<std::uint8_t>(rawData_[mthd + 12]) << 8) |
                         static_cast<std::uint8_t>(rawData_[mthd + 13]);
    int ppqn = division & 0x7FFF;
    if (ppqn <= 0) ppqn = kKorgPpqn;
    const double scale = static_cast<double>(kKorgPpqn) / static_cast<double>(ppqn);

    const auto readVlq = [this](int& p) -> int {
        int v = 0;
        int guard = 0;
        while (p < rawData_.size() && guard++ < 5) {
            const std::uint8_t b = static_cast<std::uint8_t>(rawData_[p++]);
            v = (v << 7) | (b & 0x7F);
            if ((b & 0x80) == 0) break;
        }
        return v;
    };
    const auto be32 = [this](int p) -> std::uint32_t {
        return (static_cast<std::uint32_t>(static_cast<std::uint8_t>(rawData_[p])) << 24) |
               (static_cast<std::uint32_t>(static_cast<std::uint8_t>(rawData_[p + 1])) << 16) |
               (static_cast<std::uint32_t>(static_cast<std::uint8_t>(rawData_[p + 2])) << 8) |
               static_cast<std::uint32_t>(static_cast<std::uint8_t>(rawData_[p + 3]));
    };

    QHash<int, QList<KorgStyleMidiEvent>> byChannel;
    int maxTick = 0;
    int numerator = 4;
    int denominator = 4;

    int pos = mthd + 14;
    for (int t = 0; t < ntracks && pos + 8 <= rawData_.size(); ++t) {
        if (QByteArray::fromRawData(rawData_.constData() + pos, 4) != QByteArrayLiteral("MTrk")) {
            break;
        }
        const std::uint32_t len = be32(pos + 4);
        int p = pos + 8;
        const int end = std::min<int>(p + static_cast<int>(len), rawData_.size());
        int absTick = 0;
        std::uint8_t lastStatus = 0;
        while (p < end) {
            absTick += readVlq(p);
            if (p >= end) break;
            std::uint8_t status = static_cast<std::uint8_t>(rawData_[p]);
            if (status < 0x80) {
                status = lastStatus; // running status
            } else {
                ++p;
                lastStatus = status;
            }
            if (status == 0xFF) {
                if (p + 1 >= end) break;
                const std::uint8_t metaType = static_cast<std::uint8_t>(rawData_[p++]);
                const int mlen = readVlq(p);
                const int mstart = p;
                if (metaType == 0x51 && mlen == 3 && mstart + 3 <= end && doc.tempoBpm == 0) {
                    const std::uint32_t us =
                        (static_cast<std::uint32_t>(static_cast<std::uint8_t>(rawData_[mstart])) << 16) |
                        (static_cast<std::uint32_t>(static_cast<std::uint8_t>(rawData_[mstart + 1])) << 8) |
                        static_cast<std::uint32_t>(static_cast<std::uint8_t>(rawData_[mstart + 2]));
                    if (us >= 200'000 && us <= 2'000'000) {
                        doc.tempoBpm = static_cast<int>(60'000'000u / us);
                    }
                } else if (metaType == 0x58 && mlen >= 2 && mstart + 2 <= end) {
                    numerator = static_cast<std::uint8_t>(rawData_[mstart]);
                    const int denPow = static_cast<std::uint8_t>(rawData_[mstart + 1]);
                    denominator = 1 << std::max(0, denPow);
                }
                p = mstart + mlen;
                continue;
            }
            if (status == 0xF0 || status == 0xF7) {
                const int slen = readVlq(p);
                p += slen;
                continue;
            }
            const int type = status & 0xF0;
            const int ch = status & 0x0F;
            int d1 = 0;
            int d2 = 0;
            if (type == 0xC0 || type == 0xD0) {
                if (p >= end) break;
                d1 = static_cast<std::uint8_t>(rawData_[p++]);
            } else {
                if (p + 1 >= end) break;
                d1 = static_cast<std::uint8_t>(rawData_[p++]);
                d2 = static_cast<std::uint8_t>(rawData_[p++]);
            }
            KorgStyleMidiEvent e;
            e.tick = static_cast<std::uint32_t>(std::llround(static_cast<double>(absTick) * scale));
            e.status = status;
            e.data1 = static_cast<std::uint8_t>(d1);
            e.data2 = static_cast<std::uint8_t>(d2);
            byChannel[ch].append(e);
            if (static_cast<int>(e.tick) > maxTick) maxTick = static_cast<int>(e.tick);
        }
        pos = pos + 8 + static_cast<int>(len);
    }

    for (int ch = 0; ch < 16; ++ch) {
        if (byChannel.value(ch).isEmpty()) continue;
        KorgStyleTrackData track;
        track.midiChannel = ch;
        track.isDrumOrPerc = (ch == 9 || ch == 10);
        track.events = byChannel.value(ch);
        doc.tracks.append(track);
    }

    doc.numerator = (numerator > 0) ? numerator : 4;
    doc.denominator = (denominator > 0) ? denominator : 4;
    const int barTicks = kKorgPpqn * doc.numerator;
    if (maxTick > 0) {
        const int bars = std::max(1, (maxTick + barTicks - 1) / barTicks);
        doc.lengthTicks = bars * barTicks;
    } else {
        doc.lengthTicks = barTicks;
    }
    return doc;
}

} // namespace prosound::core
