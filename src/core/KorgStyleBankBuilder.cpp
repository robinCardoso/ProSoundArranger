#include "core/KorgStyleBankBuilder.hpp"

#include "core/KorgStyleModel.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <cstdint>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace prosound::core {

namespace {

// Cabecalhos fixos do container KORF (identicos em todos os bancos do Pa; so a TOC
// muda de versao). Emitimos sempre TOC versao 0 (24 bytes/linha), que e o formato de
// um banco real (FAVORITE01.STY) e aceito pelo Pa700.
constexpr std::uint8_t kContainerId[4] = {0x01, 0x00, 0x01, 0x14};
constexpr std::uint8_t kKorfHdr[20] = {0x02, 0x00, 0x00, 0x18, 0x00, 0x00, 0x00, 0x0c,
                                       0x0b, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 'K',
                                       'O',  'R',  'F',  0x00};
constexpr std::uint8_t kTocId[4] = {0x05, 0x00, 0x00, 0x18};
constexpr std::uint8_t kXrefId[4] = {0xfe, 0x00, 0x00, 0x18};

std::uint32_t readBe32(const std::uint8_t *p) {
    return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) | static_cast<std::uint32_t>(p[3]);
}

void appendBe32(QByteArray &out, std::uint32_t v) {
    out.append(static_cast<char>((v >> 24) & 0xFFu));
    out.append(static_cast<char>((v >> 16) & 0xFFu));
    out.append(static_cast<char>((v >> 8) & 0xFFu));
    out.append(static_cast<char>(v & 0xFFu));
}

/// Linha de 24 bytes da TOC versao 0: nome(16) + 0,0 + objectType + bank + pos + b21,0,0.
QByteArray tocLine(const QString &name, std::uint8_t objectType, std::uint8_t bank,
                   std::uint8_t pos, bool stsFlag) {
    QByteArray line(24, '\0');
    const QByteArray raw = name.toLatin1();
    const int n = qMin(raw.size(), 16);
    for (int i = 0; i < n; ++i) line[i] = raw[i];
    line[18] = static_cast<char>(objectType);
    line[19] = static_cast<char>(bank);
    line[20] = static_cast<char>(pos);
    line[21] = stsFlag ? '\x01' : '\0';
    return line;
}

} // namespace

bool KorgStyleBankBuilder::buildToMemory(const QList<StyleSource> &sources, QByteArray *out,
                                         QString *err) {
    const auto fail = [err](const QString &msg) {
        if (err) *err = msg;
        return false;
    };
    if (!out) return fail(QStringLiteral("Destino de memoria invalido."));
    out->clear();
    if (sources.isEmpty()) return fail(QStringLiteral("Nenhum ritmo selecionado."));
    if (sources.size() > kMaxStylesPerBank) {
        return fail(QStringLiteral("Limite do banco do Pa700: %1 ritmo(s) (max. %2).")
                        .arg(sources.size())
                        .arg(kMaxStylesPerBank));
    }

    struct Entry {
        QByteArray styleLine;
        QByteArray stsLine;
        QByteArray styleChunk;
        QByteArray stsChunk;
        bool hasSts{false};
    };
    QList<Entry> entries;
    entries.reserve(sources.size());
    std::uint8_t bankByte = 0;

    for (int si = 0; si < sources.size(); ++si) {
        const StyleSource &src = sources.at(si);
        KorgStyleBank bank;
        if (!bank.loadFromFile(src.styPath)) {
            return fail(QStringLiteral("Banco de origem ilegivel: %1.")
                            .arg(QFileInfo(src.styPath).fileName()));
        }
        const QList<KorgBankTocEntry> &toc = bank.tocEntries();
        if (src.internalIndex < 0 || src.internalIndex >= toc.size()) {
            return fail(QStringLiteral("Ritmo %1 fora da TOC de %2.")
                            .arg(src.internalIndex)
                            .arg(QFileInfo(src.styPath).fileName()));
        }
        const KorgBankTocEntry style = toc.at(src.internalIndex);
        if (style.objectType != 2 && style.objectType != 0) {
            return fail(QStringLiteral("A entrada %1 de %2 nao e um ritmo (objectType %3).")
                            .arg(src.internalIndex)
                            .arg(QFileInfo(src.styPath).fileName())
                            .arg(style.objectType));
        }
        const QByteArray styleChunk = bank.rawChunk(src.internalIndex);
        if (styleChunk.isEmpty()) {
            return fail(QStringLiteral("Chunk do ritmo \"%1\" ilegivel em %2.")
                            .arg(style.name, QFileInfo(src.styPath).fileName()));
        }
        if (si == 0) bankByte = style.bank;

        // STS pareado: entrada objectType 7 com o mesmo pos (prefere o mesmo bank).
        int stsIdx = -1;
        for (int j = 0; j < toc.size(); ++j) {
            if (toc.at(j).objectType == 7 && toc.at(j).pos == style.pos) {
                if (toc.at(j).bank == style.bank) {
                    stsIdx = j;
                    break;
                }
                if (stsIdx < 0) stsIdx = j;
            }
        }

        Entry e;
        e.styleChunk = styleChunk;
        e.styleLine = tocLine(style.name, 2, bankByte, static_cast<std::uint8_t>(si), false);
        if (stsIdx >= 0) {
            const QByteArray stsChunk = bank.rawChunk(stsIdx);
            if (!stsChunk.isEmpty()) {
                e.stsChunk = stsChunk;
                e.stsLine = tocLine(toc.at(stsIdx).name, 7, bankByte, static_cast<std::uint8_t>(si), true);
                e.hasSts = true;
            }
        }
        entries.append(e);
    }

    // TOC: primeiro os estilos, depois os STS (mesma ordem de pos).
    QByteArray tocPayload;
    for (const Entry &e : entries) tocPayload += e.styleLine;
    for (const Entry &e : entries) {
        if (e.hasSts) tocPayload += e.stsLine;
    }

    QByteArray buf;
    buf.reserve(256 * 1024);
    buf.append(reinterpret_cast<const char *>(kContainerId), 4);
    appendBe32(buf, 0); // size (preenchido no fim)
    buf.append(reinterpret_cast<const char *>(kKorfHdr), 20);
    const std::size_t tocOffset = static_cast<std::size_t>(buf.size()); // = 28
    buf.append(reinterpret_cast<const char *>(kTocId), 4);
    appendBe32(buf, static_cast<std::uint32_t>(tocPayload.size()));
    buf += tocPayload;

    QList<std::uint32_t> chunkOffs;
    chunkOffs.reserve(entries.size() * 2);
    for (const Entry &e : entries) {
        chunkOffs.append(static_cast<std::uint32_t>(buf.size()));
        buf += e.styleChunk;
    }
    for (const Entry &e : entries) {
        if (!e.hasSts) continue;
        chunkOffs.append(static_cast<std::uint32_t>(buf.size()));
        buf += e.stsChunk;
    }

    QList<std::uint32_t> offs;
    offs.reserve(chunkOffs.size() + 1);
    offs.append(static_cast<std::uint32_t>(tocOffset));
    offs += chunkOffs;

    QByteArray xrefPayload;
    xrefPayload += QByteArrayLiteral("KBEG");
    for (std::uint32_t o : offs) appendBe32(xrefPayload, o);
    xrefPayload += QByteArrayLiteral("KEND");
    appendBe32(xrefPayload, static_cast<std::uint32_t>(offs.size()));

    buf.append(reinterpret_cast<const char *>(kXrefId), 4);
    appendBe32(buf, static_cast<std::uint32_t>(xrefPayload.size()));
    buf += xrefPayload;

    const std::uint32_t containerSize = static_cast<std::uint32_t>(buf.size() - 8);
    buf[4] = static_cast<char>((containerSize >> 24) & 0xFFu);
    buf[5] = static_cast<char>((containerSize >> 16) & 0xFFu);
    buf[6] = static_cast<char>((containerSize >> 8) & 0xFFu);
    buf[7] = static_cast<char>(containerSize & 0xFFu);

    *out = buf;
    return true;
}

TransferResult KorgStyleBankBuilder::build(const QList<StyleSource> &sources,
                                           const QString &outPath, int maxStyles) {
    TransferResult r;
    if (sources.size() > maxStyles) {
        r.error = QStringLiteral("Limite do banco do Pa700: %1 ritmo(s) (max. %2).")
                      .arg(sources.size())
                      .arg(maxStyles);
        return r;
    }
    QByteArray bytes;
    QString err;
    if (!buildToMemory(sources, &bytes, &err)) {
        r.error = err;
        return r;
    }

    const QString part = outPath + QStringLiteral(".part");
    QFile::remove(part);
    {
        QFile f(part);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            r.error = QStringLiteral("Nao foi possivel gravar o banco novo.");
            return r;
        }
        if (f.write(bytes) != bytes.size()) {
            f.close();
            QFile::remove(part);
            r.error = QStringLiteral("Falha ao gravar o banco novo (I/O).");
            return r;
        }
        f.flush();
        f.close();
    }

    // Validacao: reabrir e conferir contagem, ordem e bytes de cada chunk.
    KorgStyleBank check;
    if (!check.loadFromFile(part)) {
        QFile::remove(part);
        r.error = QStringLiteral("Banco novo invalido (nao reabriu). Nada foi enviado.");
        return r;
    }
    const QList<KorgStyleSummary> sums = check.styleSummaries();
    if (sums.size() != sources.size()) {
        QFile::remove(part);
        r.error = QStringLiteral("Banco novo tem %1 ritmo(s) em vez de %2. Nada foi enviado.")
                      .arg(sums.size())
                      .arg(sources.size());
        return r;
    }
    for (int i = 0; i < sources.size(); ++i) {
        KorgStyleBank srcBank;
        if (!srcBank.loadFromFile(sources.at(i).styPath)) {
            QFile::remove(part);
            r.error = QStringLiteral("Origem %1 ilegivel na verificacao.")
                          .arg(QFileInfo(sources.at(i).styPath).fileName());
            return r;
        }
        if (check.rawChunk(i) != srcBank.rawChunk(sources.at(i).internalIndex)) {
            QFile::remove(part);
            r.error = QStringLiteral("Ritmo %1 nao ficou intacto apos a montagem. Nada foi enviado.")
                          .arg(i + 1);
            return r;
        }
    }

    bool ok = false;
    const QString pN = QDir::toNativeSeparators(part);
    const QString dN = QDir::toNativeSeparators(outPath);
#ifdef Q_OS_WIN
    if (QFile::exists(outPath)) {
        ok = MoveFileExW(reinterpret_cast<const wchar_t *>(pN.utf16()),
                         reinterpret_cast<const wchar_t *>(dN.utf16()),
                         MOVEFILE_REPLACE_EXISTING) != 0;
    } else {
        ok = QFile::rename(part, outPath);
    }
#else
    if (QFile::exists(outPath)) QFile::remove(outPath);
    ok = QFile::rename(part, outPath);
#endif
    if (!ok) {
        QFile::remove(part);
        r.error = QStringLiteral("Falha ao finalizar o banco novo.");
        return r;
    }
    r.ok = true;
    r.finalFileName = QFileInfo(outPath).fileName();
    r.bytesCopied = bytes.size();
    return r;
}

} // namespace prosound::core
