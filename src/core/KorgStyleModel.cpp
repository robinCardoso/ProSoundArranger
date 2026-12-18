#include "KorgStyleModel.hpp"

#include <QFile>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>

namespace prosound::core {

namespace {

inline std::uint16_t readBe16(const std::uint8_t *p) {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8) | p[1]);
}
inline std::uint32_t readBe32(const std::uint8_t *p) {
    return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) | static_cast<std::uint32_t>(p[3]);
}
inline std::uint32_t readLe32(const std::uint8_t *p) {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

struct RawChunkHeader {
    std::uint32_t id{0};
    std::uint8_t type{0};
    std::uint8_t verMajor{0};
    std::uint8_t verMinor{0};
    std::uint8_t flags{0};
    std::uint32_t size{0};
    std::size_t payloadOffset{0};
};

bool readChunkAt(const std::uint8_t *buf, std::size_t len, std::size_t offset,
                 RawChunkHeader &out) {
    if (offset + 8 > len) return false;
    out.id = readBe32(buf + offset);
    out.type = static_cast<std::uint8_t>(out.id >> 24);
    out.verMajor = static_cast<std::uint8_t>((out.id >> 16) & 0xFFu);
    out.verMinor = static_cast<std::uint8_t>((out.id >> 8) & 0xFFu);
    out.flags = static_cast<std::uint8_t>(out.id & 0xFFu);
    out.size = readBe32(buf + offset + 4);
    out.payloadOffset = offset + 8;
    return out.payloadOffset + out.size <= len;
}

struct KorgEvent {
    enum class Type {
        NoteOff = 0,
        NoteOn = 1,
        ControlChange = 3,
        Aftertouch = 5,
        PitchBend = 6,
        MetaEvent = 9,
        RxNoiseOff = 12,
        RxNoiseOn = 13,
        DeltaTime = 100
    };
    Type type{Type::NoteOn};
    std::uint16_t value1{0};
    std::uint16_t value2{0};
    std::uint8_t metaType{0};
    std::uint32_t tempoUs{0};
    bool hasTempo{false};
};

bool decodeKorgMidiEvents(const std::uint8_t *ev, std::size_t evLen, QList<KorgEvent> &out) {
    out.clear();
    std::size_t i = 0;
    bool foundEnd = false;
    while (!foundEnd && i < evLen) {
        std::uint8_t eventType = ev[i++];
        if (eventType & 0x80u) {
            std::uint32_t delta = 0;
            while (eventType & 0x80u) {
                delta = (delta << 7) | (eventType & 0x7Fu);
                if (i >= evLen) return false;
                eventType = ev[i++];
            }
            KorgEvent dt;
            dt.type = KorgEvent::Type::DeltaTime;
            dt.value1 = static_cast<std::uint16_t>(std::min<std::uint32_t>(delta, 0xFFFFu));
            out.push_back(dt);
        }
        KorgEvent kev;
        if (eventType & 0x40u) {
            eventType &= ~0x40u;
            if (i >= evLen) return false;
            ++i;
        }
        switch (eventType) {
        case 0:
        case 1:
        case 3:
        case 12:
        case 13: {
            if (i + 2 > evLen) return false;
            kev.type = static_cast<KorgEvent::Type>(eventType);
            kev.value1 = ev[i++];
            kev.value2 = static_cast<std::uint8_t>(ev[i++] & 0x7Fu);
            out.push_back(kev);
            break;
        }
        case 5: {
            if (i + 1 > evLen) return false;
            kev.type = KorgEvent::Type::Aftertouch;
            kev.value1 = static_cast<std::uint16_t>(ev[i++] & 0x7Fu);
            out.push_back(kev);
            break;
        }
        case 6: {
            if (i + 2 > evLen) return false;
            const std::uint8_t b1 = static_cast<std::uint8_t>(ev[i++] & 0x7Fu);
            const std::uint8_t b2 = static_cast<std::uint8_t>(ev[i++] & 0x7Fu);
            kev.type = KorgEvent::Type::PitchBend;
            kev.value1 = static_cast<std::uint16_t>((static_cast<std::uint16_t>(b2) << 7) | b1);
            out.push_back(kev);
            break;
        }
        case 9: {
            if (i + 3 > evLen) return false;
            kev.type = KorgEvent::Type::MetaEvent;
            kev.metaType = ev[i++];
            const std::uint8_t l1 = ev[i++];
            const std::uint8_t l2 = ev[i++];
            const std::uint16_t mlen =
                static_cast<std::uint16_t>((static_cast<std::uint16_t>(l1) << 7) | (l2 & 0x7Fu));
            if (i + mlen > evLen) return false;
            if (kev.metaType == 0x51u && mlen == 3u) {
                kev.tempoUs = (static_cast<std::uint32_t>(ev[i]) << 16) |
                              (static_cast<std::uint32_t>(ev[i + 1]) << 8) |
                              static_cast<std::uint32_t>(ev[i + 2]);
                kev.hasTempo = true;
            }
            i += mlen;
            out.push_back(kev);
            if (kev.metaType == 0x2Fu) foundEnd = true;
            break;
        }
        default:
            return false;
        }
    }
    return true;
}

bool decompressOc31(const std::uint8_t *src, std::size_t srcLen, QByteArray &outData) {
    if (srcLen < 8) return false;
    if (std::memcmp(src, "OC31", 4) != 0 && std::memcmp(src, "OC32", 4) != 0 &&
        std::memcmp(src, "OC20", 4) != 0) {
        return false;
    }
    const std::uint32_t expectedSize = readLe32(src + 4);
    if (expectedSize == 0 || expectedSize > 64u * 1024u * 1024u) return false;
    outData.clear();
    outData.reserve(static_cast<int>(expectedSize));
    std::size_t pos = 8;
    while (static_cast<std::uint32_t>(outData.size()) < expectedSize) {
        if (pos >= srcLen) return false;
        const std::uint8_t flag = src[pos++];
        if (flag & 0xF0u) {
            std::uint32_t length = 0;
            std::uint32_t offset = 0;
            std::uint32_t extra = 0;
            if (flag & 0xC0u) {
                if (pos >= srcLen) return false;
                const std::uint8_t packed = src[pos++];
                length = static_cast<std::uint32_t>(flag >> 5) + 1u;
                offset = (static_cast<std::uint32_t>(flag & 0x1Fu) << 6) | (packed >> 2);
                extra = packed & 0x03u;
            } else if (flag & 0x20u) {
                const std::uint8_t ind = flag & 0x1Fu;
                if (ind == 0) {
                    if (pos >= srcLen) return false;
                    length = static_cast<std::uint32_t>(src[pos++]) + 0x22u;
                } else if (ind == 1) {
                    if (pos + 2 > srcLen) return false;
                    length = readBe16(src + pos);
                    pos += 2;
                } else {
                    length = static_cast<std::uint32_t>(ind) + 2u;
                }
                if (pos + 2 > srcLen) return false;
                const std::uint16_t tmp = readBe16(src + pos);
                pos += 2;
                offset = tmp >> 2;
                extra = tmp & 0x03u;
            } else {
                const std::uint8_t ind = flag & 0x07u;
                if (ind == 0) {
                    if (pos >= srcLen) return false;
                    length = static_cast<std::uint32_t>(src[pos++]) + 0x0Au;
                } else if (ind == 1) {
                    if (pos + 2 > srcLen) return false;
                    length = readBe16(src + pos);
                    pos += 2;
                } else {
                    length = static_cast<std::uint32_t>(ind) + 2u;
                }
                if (pos + 2 > srcLen) return false;
                const std::uint16_t tmp = readBe16(src + pos);
                pos += 2;
                offset = static_cast<std::uint32_t>(tmp >> 2) + 0x4000u;
                extra = tmp & 0x03u;
                if (flag & 0x08u) offset += 0x4000u;
            }
            const int curOut = outData.size();
            if (offset + 1u > static_cast<std::uint32_t>(curOut)) return false;
            int copySrc = curOut - static_cast<int>(offset + 1u);
            for (std::uint32_t k = 0; k < length; ++k) {
                outData.append(outData.at(copySrc++));
            }
            if (extra > 0) {
                if (pos + extra > srcLen) return false;
                outData.append(reinterpret_cast<const char *>(src + pos), static_cast<int>(extra));
                pos += extra;
            }
        } else {
            std::uint32_t length = 0;
            if (flag == 0) {
                if (pos >= srcLen) return false;
                length = static_cast<std::uint32_t>(src[pos++]) + 0x12u;
            } else if (flag == 1) {
                if (pos + 2 > srcLen) return false;
                length = readBe16(src + pos);
                pos += 2;
            } else {
                length = static_cast<std::uint32_t>(flag) + 2u;
            }
            if (pos + length > srcLen) return false;
            outData.append(reinterpret_cast<const char *>(src + pos), static_cast<int>(length));
            pos += length;
        }
    }
    if (outData.size() > static_cast<int>(expectedSize)) {
        outData.truncate(static_cast<int>(expectedSize));
    }
    return static_cast<std::uint32_t>(outData.size()) == expectedSize;
}

const char *accompTrackName(int id) {
    static const char *names[8] = {"Drum", "Perc", "Bass", "Acc1", "Acc2", "Acc3", "Acc4", "Acc5"};
    return (id >= 0 && id < 8) ? names[id] : "Acc1";
}
int accompTrackChannel(int id) {
    static const int ch[8] = {9, 10, 8, 11, 12, 13, 14, 15};
    return (id >= 0 && id < 8) ? ch[id] : 11;
}

} // namespace

QString KorgStyleBank::formatElementsMask(std::uint16_t mask) {
    if (mask == 0) {
        return QStringLiteral("nao lidas");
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

    return parts.isEmpty() ? QStringLiteral("nao lidas") : parts.join(QStringLiteral(", "));
}

bool KorgStyleBank::loadFromFile(const QString &styFilePath) {
    rawData_.clear();
    toc_.clear();
    dataOffsets_.clear();
    tocVerMajor_ = 0;
    tocVerMinor_ = 0;

    QFile f(styFilePath);
    if (!f.open(QIODevice::ReadOnly)) return false;
    rawData_ = f.readAll();
    const auto *d = reinterpret_cast<const std::uint8_t *>(rawData_.constData());
    const std::size_t n = static_cast<std::size_t>(rawData_.size());
    if (n < 32) return false;

    RawChunkHeader container;
    if (!readChunkAt(d, n, 0, container) || container.type != 0x01) return false;
    RawChunkHeader korfHdr;
    if (!readChunkAt(d, n, 8, korfHdr) || korfHdr.type != 0x02 || korfHdr.size != 12 ||
        std::memcmp(d + korfHdr.payloadOffset + 7, "KORF", 4) != 0) {
        return false;
    }
    const std::size_t tocOff = korfHdr.payloadOffset + korfHdr.size;
    RawChunkHeader tocHdr;
    if (!readChunkAt(d, n, tocOff, tocHdr) || tocHdr.type != 0x05) return false;
    tocVerMajor_ = tocHdr.verMajor;
    tocVerMinor_ = tocHdr.verMinor;
    const std::size_t tocStart = tocHdr.payloadOffset;
    const std::size_t tocEnd = tocStart + tocHdr.size;

    if (tocVerMajor_ == 0) {
        constexpr std::size_t kLine = 24;
        if (tocHdr.size % kLine != 0) return false;
        for (std::size_t p = tocStart; p + kLine <= tocEnd; p += kLine) {
            KorgBankTocEntry e;
            const QByteArray rawName(reinterpret_cast<const char *>(d + p), 16);
            const int nul = rawName.indexOf('\0');
            e.name = QString::fromLatin1(nul >= 0 ? rawName.left(nul) : rawName).trimmed();
            e.objectType = d[p + 18];
            e.bank = d[p + 19];
            e.pos = d[p + 20];
            toc_.append(e);
        }
    } else if (tocVerMajor_ == 1) {
        std::size_t p = tocStart;
        while (p + 4 <= tocEnd) {
            const std::uint16_t entrySize = readBe16(d + p);
            const std::uint16_t nProps = readBe16(d + p + 2);
            if (p + 2 + entrySize > tocEnd || entrySize < 4) break;
            KorgBankTocEntry e;
            std::size_t q = p + 4;
            const std::size_t propLimit = p + 2 + entrySize;
            for (std::uint16_t k = 0; k < nProps && q + 4 <= propLimit; ++k) {
                const std::uint16_t pt = readBe16(d + q);
                const std::uint16_t psz = readBe16(d + q + 2);
                q += 4;
                if (q + psz > propLimit) break;
                if (pt == 0 && psz >= 3) {
                    e.objectType = d[q];
                    e.bank = d[q + 1];
                    e.pos = d[q + 2];
                } else if (pt == 2 && psz > 0) {
                    const QByteArray rawName(reinterpret_cast<const char *>(d + q), psz);
                    const int nul = rawName.indexOf('\0');
                    e.name = QString::fromLatin1(nul >= 0 ? rawName.left(nul) : rawName).trimmed();
                }
                q += psz;
            }
            toc_.append(e);
            p += 2 + entrySize;
        }
    } else {
        return false;
    }

    if (n >= 24) {
        const std::uint32_t nXref = readBe32(d + n - 4);
        const std::size_t span = static_cast<std::size_t>(nXref) * 4 + 20;
        if (span <= n) {
            const std::size_t xrefOff = n - span;
            RawChunkHeader xh;
            if (readChunkAt(d, n, xrefOff, xh) && xh.type == 0xFE &&
                std::memcmp(d + xh.payloadOffset, "KBEG", 4) == 0) {
                QList<std::uint32_t> offs;
                for (std::uint32_t i = 0; i < nXref; ++i) {
                    offs.append(readBe32(d + xh.payloadOffset + 4 + i * 4));
                }
                const int base = (offs.size() == toc_.size() + 1) ? 1 : 0;
                for (int i = 0; i < toc_.size() && base + i < offs.size(); ++i) {
                    dataOffsets_.append(offs[base + i]);
                }
            }
        }
    }
    return !toc_.isEmpty();
}

QList<KorgStyleSummary> KorgStyleBank::styleSummaries() const {
    QList<KorgStyleSummary> result;
    for (int i = 0; i < toc_.size(); ++i) {
        const auto &e = toc_[i];
        if (e.objectType != 2 && e.objectType != 0) continue;
        KorgStyleSummary s;
        s.name = e.name;
        s.internalIndex = i;
        result.append(s);
    }
    return result;
}

qint64 KorgStyleBank::rawChunkSpan(int internalIndex) const {
    if (internalIndex < 0 || internalIndex >= dataOffsets_.size()) return -1;
    const std::uint32_t off = dataOffsets_[internalIndex];
    const std::size_t n = static_cast<std::size_t>(rawData_.size());
    if (off == 0 || static_cast<std::size_t>(off) + 8 > n) return -1;
    const auto *d = reinterpret_cast<const std::uint8_t *>(rawData_.constData());
    const std::uint32_t size = readBe32(d + off + 4);
    const qint64 span = 8 + static_cast<qint64>(size);
    if (static_cast<std::size_t>(off) + static_cast<std::size_t>(span) > n) return -1;
    return span;
}

QByteArray KorgStyleBank::rawChunk(int internalIndex) const {
    const qint64 span = rawChunkSpan(internalIndex);
    if (span <= 0) return QByteArray();
    return rawData_.mid(static_cast<int>(dataOffsets_[internalIndex]), static_cast<int>(span));
}

KorgStyleDocument KorgStyleBank::parseStyleByIndex(int internalIndex) const {
    KorgStyleDocument doc;
    doc.internalIndex = internalIndex;
    if (internalIndex < 0 || internalIndex >= toc_.size()) return doc;
    doc.name = toc_[internalIndex].name;
    doc.tempoBpm = 0;

    const auto *d = reinterpret_cast<const std::uint8_t *>(rawData_.constData());
    const std::size_t n = static_cast<std::size_t>(rawData_.size());
    const std::uint32_t rootOff =
        (internalIndex < dataOffsets_.size()) ? dataOffsets_[internalIndex] : 0u;
    if (rootOff == 0 || rootOff + 8 > n) return doc;

    RawChunkHeader root;
    if (!readChunkAt(d, n, rootOff, root)) return doc;

    QByteArray decomp;
    const std::uint8_t *tb = d;
    std::size_t tn = n;
    std::size_t walkStart = root.payloadOffset;
    std::size_t walkEnd = std::min<std::size_t>(root.payloadOffset + root.size, n);
    if (root.size >= 8 && (std::memcmp(d + root.payloadOffset, "OC31", 4) == 0 ||
                           std::memcmp(d + root.payloadOffset, "OC32", 4) == 0 ||
                           std::memcmp(d + root.payloadOffset, "OC20", 4) == 0)) {
        if (!decompressOc31(d + root.payloadOffset, root.size, decomp)) return doc;
        tb = reinterpret_cast<const std::uint8_t *>(decomp.constData());
        tn = static_cast<std::size_t>(decomp.size());
        walkStart = 0;
        walkEnd = tn;
    }

    QList<std::uint32_t> mapIdx;
    QList<QList<KorgEvent>> rawTracks;
    QList<KorgEvent> masterEvents;
    QVector<KorgStyleElement> elements;
    int elementOrdinal = 0;
    int runningTrackBaseIndex = 0;

    std::function<void(std::size_t, std::size_t)> walk;
    walk = [&](std::size_t s, std::size_t e) {
        std::size_t pos = s;
        while (pos + 8 <= e) {
            RawChunkHeader ch;
            if (!readChunkAt(tb, tn, pos, ch)) break;
            if (ch.type == 0x02) { // MIDITrackList
                std::size_t mp = ch.payloadOffset;
                const std::size_t me = std::min<std::size_t>(ch.payloadOffset + ch.size, e);
                while (mp + 8 <= me) {
                    RawChunkHeader mch;
                    if (!readChunkAt(tb, tn, mp, mch)) break;
                    if (mch.type == 0x01) {
                        if (mch.size >= 4) {
                            const std::uint16_t nE = readBe16(tb + mch.payloadOffset + 2);
                            for (std::uint16_t i = 0; i < nE && 4u + (i + 1u) * 2u <= mch.size; ++i)
                                mapIdx.append(readBe16(tb + mch.payloadOffset + 4 + i * 2));
                        }
                    } else if (mch.size >= 8) {
                        const std::uint16_t dataLen = readBe16(tb + mch.payloadOffset + 6);
                        QList<KorgEvent> evs;
                        if (8u + dataLen <= mch.size)
                            decodeKorgMidiEvents(tb + mch.payloadOffset + 8, dataLen, evs);
                        rawTracks.append(evs);
                    }
                    mp = mch.payloadOffset + mch.size;
                }
            } else if (ch.type == 0x03 && elementOrdinal < 15) { // StyleElementData
                KorgStyleElement el;
                el.id = static_cast<KorgStyleElementId>(elementOrdinal);
                el.cvs.resize((elementOrdinal < 4) ? 6 : 2);
                int remCvFlags = 0;
                int nextCv = 0;
                std::size_t ep = ch.payloadOffset;
                const std::size_t ee = std::min<std::size_t>(ch.payloadOffset + ch.size, e);
                while (ep + 8 <= ee) {
                    RawChunkHeader ech;
                    if (!readChunkAt(tb, tn, ep, ech)) break;
                    if (ech.type == 0x01 && ech.size >= 4) { // StyleElementInfo
                        el.cvWithDataMask = tb[ech.payloadOffset];
                        remCvFlags = el.cvWithDataMask;
                        if (el.trackCfg.size() < 8) el.trackCfg.resize(8);
                        const std::size_t pEnd = std::min<std::size_t>(ech.payloadOffset + ech.size, ee);
                        std::size_t q = ech.payloadOffset + 1;
                        if (ech.verMajor == 0 && q < pEnd) {
                            // v0: NTT global do elemento (vale p/ todas as trilhas).
                            const int gNtt = tb[q++];
                            for (int t = 0; t < el.trackCfg.size(); ++t) el.trackCfg[t].ntt = gNtt;
                        }
                        if (q < pEnd) {
                            const std::uint8_t encTs = tb[q++];
                            el.numerator = std::max(1, static_cast<int>(encTs >> 3));
                            el.denominator = std::max(1, 1 << (encTs & 0x07u));
                        }
                        if (q < pEnd) {
                            const int nChord = tb[q++];
                            const int count = std::min(nChord, 24);
                            el.chordTable.entryCount = count;
                            for (int c = 0; c < count && q + static_cast<std::size_t>(c) < pEnd; ++c)
                                el.chordTable.entries[c] = tb[q + c];
                        }
                        el.hasData = true;
                    } else if (ech.type == 0x02 && ech.size >= 48) { // TrackConfig 8x6
                        el.cfgMsb.clear();
                        el.cfgLsb.clear();
                        el.cfgProg.clear();
                        if (el.trackCfg.size() < 8) el.trackCfg.resize(8);
                        for (int t = 0; t < 8; ++t) {
                            const std::size_t o = ech.payloadOffset + t * 6;
                            KorgTrackConfig& tc = el.trackCfg[t];
                            tc.expression = tb[o + 0];
                            tc.msb = tb[o + 1];
                            tc.lsb = tb[o + 2];
                            tc.program = tb[o + 3];
                            tc.keyLo = tb[o + 4];
                            tc.keyHi = tb[o + 5];
                            el.cfgMsb.append(tc.msb);
                            el.cfgLsb.append(tc.lsb);
                            el.cfgProg.append(tc.program);
                        }
                        const std::size_t pEnd = std::min<std::size_t>(ech.payloadOffset + ech.size, ee);
                        std::size_t q = ech.payloadOffset + 48;
                        if (ech.verMinor >= 1 && q + 24 <= pEnd) q += 24;
                        if (ech.verMinor >= 2 && q + 8 <= pEnd) {
                            for (int t = 0; t < 8; ++t) el.trackCfg[t].ntt = tb[q + t];
                        }
                    } else if (ech.type == 0x03) { // Chord Variation
                        while (nextCv < el.cvs.size() && (remCvFlags & 1) == 0) {
                            ++nextCv;
                            remCvFlags >>= 1;
                        }
                        if (nextCv >= el.cvs.size()) {
                            ep = ech.payloadOffset + ech.size;
                            continue;
                        }
                        const int cvIdx = nextCv++;
                        remCvFlags >>= 1;
                        KorgChordVariation &cv = el.cvs[cvIdx];
                        cv.available = true;
                        cv.trackBaseIndex = runningTrackBaseIndex;
                        std::uint16_t masterLen = 0;
                        if (ech.size >= 8) {
                            masterLen = readBe16(tb + ech.payloadOffset + 6);
                        }
                        if (8u + masterLen <= ech.size) {
                            QList<KorgEvent> mev;
                            decodeKorgMidiEvents(tb + ech.payloadOffset + 8, masterLen, mev);
                            masterEvents.append(mev);
                        }
                        const std::size_t mapAt = ech.payloadOffset + 8 + masterLen;
                        if (mapAt < ee) {
                            const std::uint8_t nMap = tb[mapAt];
                            for (std::uint8_t m = 0; m < nMap && mapAt + 1u + m * 2u + 1u < ee; ++m) {
                                KorgCvTrackMapping tm;
                                tm.trackType = tb[mapAt + 1u + m * 2u];
                                tm.trackId = tb[mapAt + 1u + m * 2u + 1u];
                                cv.mapping.append(tm);
                            }
                            runningTrackBaseIndex += nMap;
                        }
                        el.hasData = true;
                    }
                    ep = ech.payloadOffset + ech.size;
                }
                elements.append(el);
                ++elementOrdinal;
            } else if (ch.type == 0x01 || ch.type == 0x06) {
                walk(ch.payloadOffset, std::min<std::size_t>(ch.payloadOffset + ch.size, e));
            }
            pos = ch.payloadOffset + ch.size;
        }
    };
    walk(walkStart, walkEnd);

    auto materializeCv = [&](const KorgStyleElement &el, const KorgChordVariation &cv,
                             int *outMaxTick) -> QList<KorgStyleTrackData> {
        QList<KorgStyleTrackData> out;
        for (int id = 0; id < 8; ++id) {
            KorgStyleTrackData track;
            track.midiChannel = accompTrackChannel(id);
            track.isDrumOrPerc = (id == 0 || id == 1);
            track.name = QString::fromLatin1(accompTrackName(id));
            track.msb = el.cfgMsb.value(id);
            track.lsb = el.cfgLsb.value(id);
            track.program = el.cfgProg.value(id);
            track.expression = (id < el.trackCfg.size()) ? el.trackCfg.at(id).expression : 127;
            out.append(track);
        }
        int maxTick = 0;
        for (int m = 0; m < cv.mapping.size(); ++m) {
            const int id = std::clamp(cv.mapping[m].trackId, 0, 7);
            const int rel = cv.trackBaseIndex + m;
            const std::uint32_t mapVal = (rel < mapIdx.size()) ? mapIdx[rel] : 0u;
            if (mapVal == 0 || static_cast<int>(mapVal) - 1 >= rawTracks.size()) continue;
            const int rawIdx = static_cast<int>(mapVal) - 1;
            const int ch = out[id].midiChannel;
            int tick = 0;
            for (const KorgEvent &e : rawTracks[rawIdx]) {
                if (e.type == KorgEvent::Type::DeltaTime) {
                    tick += e.value1;
                    maxTick = std::max(maxTick, tick);
                    continue;
                }
                KorgStyleMidiEvent ev;
                ev.tick = static_cast<std::uint32_t>(tick);
                switch (e.type) {
                case KorgEvent::Type::NoteOn:
                case KorgEvent::Type::RxNoiseOn:
                    ev.status = static_cast<std::uint8_t>(0x90 | ch);
                    ev.data1 = static_cast<std::uint8_t>(e.value1 & 0x7F);
                    ev.data2 = static_cast<std::uint8_t>(e.value2 & 0x7F);
                    break;
                case KorgEvent::Type::NoteOff:
                case KorgEvent::Type::RxNoiseOff:
                    ev.status = static_cast<std::uint8_t>(0x80 | ch);
                    ev.data1 = static_cast<std::uint8_t>(e.value1 & 0x7F);
                    ev.data2 = static_cast<std::uint8_t>(e.value2 & 0x7F);
                    break;
                case KorgEvent::Type::ControlChange:
                    ev.status = static_cast<std::uint8_t>(0xB0 | ch);
                    ev.data1 = static_cast<std::uint8_t>(e.value1 & 0x7F);
                    ev.data2 = static_cast<std::uint8_t>(e.value2 & 0x7F);
                    break;
                case KorgEvent::Type::Aftertouch:
                    ev.status = static_cast<std::uint8_t>(0xD0 | ch);
                    ev.data1 = static_cast<std::uint8_t>(e.value1 & 0x7F);
                    break;
                case KorgEvent::Type::PitchBend:
                    ev.status = static_cast<std::uint8_t>(0xE0 | ch);
                    ev.data1 = static_cast<std::uint8_t>(e.value1 & 0x7F);
                    ev.data2 = static_cast<std::uint8_t>((e.value1 >> 7) & 0x7F);
                    break;
                default:
                    continue;
                }
                out[id].events.append(ev);
            }
        }
        for (KorgStyleTrackData &t : out) {
            std::stable_sort(t.events.begin(), t.events.end(),
                             [](const KorgStyleMidiEvent &a, const KorgStyleMidiEvent &b) {
                                 return a.tick < b.tick;
                             });
        }
        if (outMaxTick) *outMaxTick = maxTick;
        return out;
    };

    int globalMaxTick = 0;
    for (KorgStyleElement &el : elements) {
        for (KorgChordVariation &cv : el.cvs) {
            if (!cv.available) continue;
            int cvMax = 0;
            cv.tracks = materializeCv(el, cv, &cvMax);
            const int elBarTicks = kKorgPpqn * std::max(1, el.numerator);
            cv.lengthTicks = (cvMax > 0)
                                 ? std::max(1, (cvMax + elBarTicks - 1) / elBarTicks) * elBarTicks
                                 : elBarTicks;
            globalMaxTick = std::max(globalMaxTick, cvMax);
        }
    }

    const int var1 = static_cast<int>(KorgStyleElementId::Var1);
    if (var1 < elements.size() && !elements[var1].cvs.isEmpty() &&
        elements[var1].cvs[0].available) {
        doc.tracks = elements[var1].cvs[0].tracks;
        doc.numerator = elements[var1].numerator;
        doc.denominator = elements[var1].denominator;
    }

    int tempoBpm = 0;
    auto scanTempo = [&tempoBpm](const KorgEvent &e) {
        if (tempoBpm == 0 && e.hasTempo && e.tempoUs >= 200000u && e.tempoUs <= 2000000u) {
            tempoBpm = static_cast<int>(60000000u / e.tempoUs);
        }
    };
    for (const auto &tr : rawTracks)
        for (const auto &e : tr) scanTempo(e);
    for (const auto &e : masterEvents) scanTempo(e);
    doc.tempoBpm = tempoBpm;

    const int barTicks = kKorgPpqn * std::max(1, doc.numerator);
    if (globalMaxTick > 0) {
        doc.lengthTicks = std::max(1, (globalMaxTick + barTicks - 1) / barTicks) * barTicks;
    } else {
        doc.lengthTicks = barTicks;
    }
    doc.elements = elements;
    return doc;
}

} // namespace prosound::core
