#include "KorgStyleModel.hpp"

#include <QFile>
#include <QHash>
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

// Descomprime um stream OC31/OC32/OC20 (usado nos objetos de estilo Korg).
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

// Evento decodificado do stream compacto Korg (opcode + dados).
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
};

// Decodifica o stream compacto de eventos Korg (nao e SMF).
bool decodeKorgMidiEvents(const std::uint8_t *ev, std::size_t evLen,
                          QList<KorgEvent> &out) {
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
            ++i; // byte adicional ignorado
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
            i += mlen;
            out.push_back(kev);
            if (kev.metaType == 0x2Fu) foundEnd = true;
            break;
        }
        default:
            return false; // opcode desconhecido
        }
    }
    return true;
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
            toc_.append(e); // mantem alinhamento com a XRef (inclui entradas sem nome)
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

    // XRef no fim do arquivo: offsets (dataOffset) de cada objeto da TOC.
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

KorgStyleDocument KorgStyleBank::parseStyleByIndex(int internalIndex) const {
    KorgStyleDocument doc;
    doc.internalIndex = internalIndex;
    if (internalIndex < 0 || internalIndex >= toc_.size()) return doc;
    doc.name = toc_[internalIndex].name;
    doc.tempoBpm = 0;

    const auto *d = reinterpret_cast<const std::uint8_t *>(rawData_.constData());
    const std::size_t n = static_cast<std::size_t>(rawData_.size());
    std::uint32_t rootOff = (internalIndex < dataOffsets_.size()) ? dataOffsets_[internalIndex] : 0u;
    if (rootOff == 0 || rootOff + 8 > n) return doc;

    // Coleta os streams de MIDI (MIDITrackList): ordena por ordem no arquivo.
    QList<QList<KorgEvent>> rawTracks;

    RawChunkHeader root;
    if (!readChunkAt(d, n, rootOff, root)) return doc;

    // O objeto de estilo costuma ser OC31/OC32/OC20-comprimido.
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

    std::function<void(const std::uint8_t *, std::size_t, std::size_t, std::size_t)> collectTracks;
    collectTracks = [&](const std::uint8_t *buf, std::size_t len, std::size_t start, std::size_t end) {
        std::size_t pos = start;
        while (pos + 8 <= end) {
            RawChunkHeader ch;
            if (!readChunkAt(buf, len, pos, ch)) break;
            const bool isContainer =
                (ch.type == 0x01 || ch.type == 0x02 || ch.type == 0x03 || ch.type == 0x06);
            if (isContainer) {
                collectTracks(buf, len, ch.payloadOffset,
                              std::min<std::size_t>(ch.payloadOffset + ch.size, end));
            } else if (ch.size >= 8) {
                const std::uint16_t dataLen = readBe16(buf + ch.payloadOffset + 6);
                if (8u + dataLen <= ch.size) {
                    QList<KorgEvent> evs;
                    if (decodeKorgMidiEvents(buf + ch.payloadOffset + 8, dataLen, evs) && !evs.isEmpty()) {
                        rawTracks.append(evs);
                    }
                }
            }
            pos = ch.payloadOffset + ch.size;
        }
    };
    collectTracks(tb, tn, walkStart, walkEnd);

    // Mapeamento heuristico (ate o port do mapeamento por Elemento/CV): a ordem
    // de trilhas do arquivo segue a convencao Korg de acompanhamento.
    static const int kOrder[8] = {9, 10, 8, 11, 12, 13, 14, 15};

    int maxTick = 0;
    for (int t = 0; t < rawTracks.size(); ++t) {
        KorgStyleTrackData track;
        track.midiChannel = kOrder[std::min(t, 7)];
        track.isDrumOrPerc = (track.midiChannel == 9 || track.midiChannel == 10);
        const int ch = track.midiChannel;

        int tick = 0;
        for (const KorgEvent &e : rawTracks[t]) {
            if (e.type == KorgEvent::Type::DeltaTime) {
                tick += e.value1;
                maxTick = std::max(maxTick, tick);
                continue;
            }
            KorgStyleMidiEvent out;
            out.tick = static_cast<std::uint32_t>(tick);
            switch (e.type) {
            case KorgEvent::Type::NoteOn:
            case KorgEvent::Type::RxNoiseOn:
                out.status = static_cast<std::uint8_t>(0x90 | ch);
                out.data1 = static_cast<std::uint8_t>(e.value1 & 0x7F);
                out.data2 = static_cast<std::uint8_t>(e.value2 & 0x7F);
                break;
            case KorgEvent::Type::NoteOff:
            case KorgEvent::Type::RxNoiseOff:
                out.status = static_cast<std::uint8_t>(0x80 | ch);
                out.data1 = static_cast<std::uint8_t>(e.value1 & 0x7F);
                out.data2 = static_cast<std::uint8_t>(e.value2 & 0x7F);
                break;
            case KorgEvent::Type::ControlChange:
                out.status = static_cast<std::uint8_t>(0xB0 | ch);
                out.data1 = static_cast<std::uint8_t>(e.value1 & 0x7F);
                out.data2 = static_cast<std::uint8_t>(e.value2 & 0x7F);
                break;
            case KorgEvent::Type::Aftertouch:
                out.status = static_cast<std::uint8_t>(0xD0 | ch);
                out.data1 = static_cast<std::uint8_t>(e.value1 & 0x7F);
                break;
            case KorgEvent::Type::PitchBend:
                out.status = static_cast<std::uint8_t>(0xE0 | ch);
                out.data1 = static_cast<std::uint8_t>(e.value1 & 0x7F);
                out.data2 = static_cast<std::uint8_t>((e.value1 >> 7) & 0x7F);
                break;
            case KorgEvent::Type::MetaEvent:
                if (e.metaType == 0x51 && doc.tempoBpm == 0) {
                    // Meta lido 1:1 (raro em track de acompanhamento); mantido p/ futuro.
                }
                continue;
            default:
                continue;
            }
            track.events.append(out);
        }
        if (!track.events.isEmpty()) doc.tracks.append(track);
    }

    doc.numerator = 4;
    doc.denominator = 4;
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
