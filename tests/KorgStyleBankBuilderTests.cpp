// P-USB.6 - KorgStyleBankBuilder: monta .STY novo so com os ritmos escolhidos.
// Nenhum hardware/MIDI: monta no temp, reabre e confere byte a byte.
#include "core/KorgStyleBankBuilder.hpp"
#include "core/KorgStyleModel.hpp"

#include <cassert>
#include <iostream>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>

using namespace prosound::core;

namespace {

QString setStyleDir() {
    const QStringList cands = {
        QStringLiteral("C:/Users/Robson/source/Prosound-wk/sf2/OriginalJan2025.SET/STYLE"),
        QDir::currentPath() + QStringLiteral("/sf2/OriginalJan2025.SET/STYLE"),
        QDir::currentPath() + QStringLiteral("/../sf2/OriginalJan2025.SET/STYLE"),
    };
    for (const QString& c : cands) {
        if (QDir(c).exists()) return c;
    }
    return QString();
}

QString sty(const QString& base) { return setStyleDir() + QStringLiteral("/") + base; }

int stsEntryForPos(const KorgStyleBank& b, int pos) {
    const QList<KorgBankTocEntry> toc = b.tocEntries();
    for (int i = 0; i < toc.size(); ++i) {
        if (toc.at(i).objectType == 7 && toc.at(i).pos == pos) return i;
    }
    return -1;
}

QString nameAt(const QString& bankPath, int idx) {
    KorgStyleBank b;
    if (!b.loadFromFile(bankPath)) return QString();
    const QList<KorgStyleSummary> s = b.styleSummaries();
    for (const KorgStyleSummary& e : s) {
        if (e.internalIndex == idx) return e.name;
    }
    return QString();
}

int styleCount(const QString& bankPath) {
    KorgStyleBank b;
    if (!b.loadFromFile(bankPath)) return -1;
    return b.styleSummaries().size();
}

bool anyPart(const QString& dir) {
    QDir d(dir);
    if (!d.exists()) return false;
    if (!d.entryList({QStringLiteral("*.part")}, QDir::Files).isEmpty()) return true;
    for (const QString& sub : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (anyPart(d.filePath(sub))) return true;
    }
    return false;
}

} // namespace

int main() {
    std::cout << std::unitbuf;
    if (setStyleDir().isEmpty() || styleCount(sty(QStringLiteral("FAVORITE01.STY"))) <= 0) {
        std::cout << "SKIP: fixtures .SET/STYLE ausentes\n";
        return 0;
    }

    // 1) Modo "so o selecionado": banco montado com 1 ritmo.
    {
        QTemporaryDir td;
        assert(td.isValid());
        const QString fav = sty(QStringLiteral("FAVORITE01.STY"));
        KorgStyleBank src;
        assert(src.loadFromFile(fav));
        const int idx = 12; // "Acustico 2"
        const QString expected = nameAt(fav, idx);
        const QByteArray chunk = src.rawChunk(idx);
        assert(!chunk.isEmpty());

        const QString out = td.path() + QStringLiteral("/MEUSET.STY");
        const TransferResult r = KorgStyleBankBuilder::build({{fav, idx}}, out);
        assert(r.ok);

        KorgStyleBank nb;
        assert(nb.loadFromFile(out));
        assert(nb.styleSummaries().size() == 1);
        assert(nb.styleSummaries().first().name == expected);
        assert(nb.rawChunk(0) == chunk); // chunk do estilo byte a byte
        {
            const int srcSts = stsEntryForPos(src, src.tocEntries().at(idx).pos);
            const int nbSts = stsEntryForPos(nb, nb.tocEntries().at(0).pos);
            assert(srcSts >= 0 && nbSts >= 0);
            assert(nb.tocEntries().at(nbSts).pos == nb.tocEntries().at(0).pos); // pos igual nos dois
            assert(nb.rawChunk(nbSts) == src.rawChunk(srcSts)); // chunk do STS byte a byte
        }
        assert(!anyPart(td.path()));
        std::cout << "[ok] modo 1: banco novo com 1 ritmo (" << expected.toStdString() << ")\n";
    }

    // 2) Modo "escolher varios": 3 ritmos de bancos diferentes, na ordem escolhida.
    {
        QTemporaryDir td;
        const QString f1 = sty(QStringLiteral("FAVORITE01.STY"));
        const QString f2 = sty(QStringLiteral("FAVORITE02.STY"));
        const QString u1 = sty(QStringLiteral("USER01.STY"));
        if (styleCount(f2) <= 0 || styleCount(u1) <= 0) {
            std::cout << "[skip] FAVORITE02/USER01 ausentes (modo 2)\n";
        } else {
            const QList<StyleSource> sources = {{f1, 12}, {f2, 2}, {u1, 5}};
            const QStringList expected = {nameAt(f1, 12), nameAt(f2, 2), nameAt(u1, 5)};
            QList<QByteArray> chunks;
            for (const StyleSource& s : sources) {
                KorgStyleBank b;
                assert(b.loadFromFile(s.styPath));
                chunks.append(b.rawChunk(s.internalIndex));
            }
            const QString out = td.path() + QStringLiteral("/TRES.STY");
            const TransferResult r = KorgStyleBankBuilder::build(sources, out);
            assert(r.ok);
            KorgStyleBank nb;
            assert(nb.loadFromFile(out));
            const QList<KorgStyleSummary> sums = nb.styleSummaries();
            assert(sums.size() == 3);
            for (int i = 0; i < 3; ++i) {
                assert(sums.at(i).name == expected.at(i));
                assert(nb.rawChunk(i) == chunks.at(i));
                const StyleSource& srcS = sources.at(i);
                KorgStyleBank sb;
                assert(sb.loadFromFile(srcS.styPath));
                const int srcSts = stsEntryForPos(sb, sb.tocEntries().at(srcS.internalIndex).pos);
                const int nbSts = stsEntryForPos(nb, nb.tocEntries().at(i).pos);
                assert(srcSts >= 0 && nbSts >= 0);
                assert(nb.tocEntries().at(nbSts).pos == nb.tocEntries().at(i).pos);
                assert(nb.rawChunk(nbSts) == sb.rawChunk(srcSts)); // STS byte a byte
            }
            std::cout << "[ok] modo 2: 3 ritmos de bancos diferentes na ordem ("
                      << expected.join(QStringLiteral(", ")).toStdString() << ")\n";
        }
    }

    // 3) Modo "todos do Slot": todos os ritmos do banco de origem.
    {
        QTemporaryDir td;
        const QString fav = sty(QStringLiteral("FAVORITE01.STY"));
        const int n = styleCount(fav);
        QList<StyleSource> sources;
        for (int i = 0; i < n; ++i) sources.append({fav, i});
        const QString out = td.path() + QStringLiteral("/TODOS.STY");
        const TransferResult r = KorgStyleBankBuilder::build(sources, out);
        assert(r.ok);
        KorgStyleBank nb;
        assert(nb.loadFromFile(out));
        assert(nb.styleSummaries().size() == n);
        for (int i = 0; i < n; ++i) {
            assert(nb.styleSummaries().at(i).name == nameAt(fav, i));
        }
        std::cout << "[ok] modo 3: todos do Slot (" << n << " ritmos)\n";
    }

    // 4) Negativos: vazio, acima do limite (48), origem inexistente; nada de .part.
    {
        QTemporaryDir td;
        const QString out = td.path() + QStringLiteral("/X.STY");
        assert(!KorgStyleBankBuilder::build({}, out).ok);

        QList<StyleSource> tooMany;
        for (int i = 0; i < KorgStyleBankBuilder::kMaxStylesPerBank + 1; ++i) {
            tooMany.append({sty(QStringLiteral("FAVORITE01.STY")), i % 22});
        }
        const TransferResult over = KorgStyleBankBuilder::build(tooMany, out);
        assert(!over.ok && over.error.contains(QStringLiteral("Limite")));

        const TransferResult bad =
            KorgStyleBankBuilder::build({{td.path() + QStringLiteral("/NAO_EXISTE.STY"), 0}}, out);
        assert(!bad.ok && !bad.error.isEmpty());
        assert(!QFile::exists(out));
        assert(!anyPart(td.path()));
        std::cout << "[ok] negativos: vazio/limite>48/origem inexistente bloqueiam, sem .part\n";
    }

    std::cout << "KorgStyleBankBuilderTests: ALL PASSED\n";
    return 0;
}
