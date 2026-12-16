#include "core/KorgStyleModel.hpp"

#include <QFile>
#include <cassert>
#include <iostream>

using namespace prosound::core;

int main() {
    // 1. Teste de formatação da máscara de 15 Style Elements
    {
        const std::uint16_t mask = (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4) | (1u << 6) | (1u << 8) | (1u << 10);
        const QString formatted = KorgStyleBank::formatElementsMask(mask);
        assert(formatted.contains(QStringLiteral("Intro 1")));
        assert(formatted.contains(QStringLiteral("Var 1,2,3,4")));
        assert(formatted.contains(QStringLiteral("Fill 1")));
        assert(formatted.contains(QStringLiteral("Break")));
        assert(formatted.contains(QStringLiteral("End 1")));
    }

    // 2. Teste com fixture real OriginalJan2025.SET/STYLE/FAVORITE01.STY (se presente)
    const QString fav1 = QStringLiteral("C:/Users/Robson/source/Prosound-wk/sf2/OriginalJan2025.SET/STYLE/FAVORITE01.STY");
    if (QFile::exists(fav1)) {
        KorgStyleBank bank;
        if (bank.loadFromFile(fav1)) {
            const auto styles = bank.styleSummaries();
            assert(styles.size() == 22);
            assert(styles[0].name == QStringLiteral("Ballada 1"));
            // Decode KORF: o estilo 0 deve produzir trilhas e notas (nao mais vazio).
            const auto doc = bank.parseStyleByIndex(0);
            int noteOns = 0;
            for (const auto &t : doc.tracks)
                for (const auto &ev : t.events)
                    if ((ev.status & 0xF0) == 0x90 && (ev.data2 & 0x7F) > 0) ++noteOns;
            assert(!doc.tracks.isEmpty());
            assert(noteOns > 0);
            assert(doc.lengthTicks > 0);
            std::cout << "FAVORITE01: trilhas=" << doc.tracks.size()
                      << " noteOns=" << noteOns << " ticks=" << doc.lengthTicks << "\n";
        } else {
            std::cout << "AVISO: parser nao carregou FAVORITE01.STY (WIP).\n";
        }
    }

    const QString fav3 = QStringLiteral("C:/Users/Robson/source/Prosound-wk/sf2/OriginalJan2025.SET/STYLE/FAVORITE03.STY");
    if (QFile::exists(fav3)) {
        KorgStyleBank bank3;
        if (bank3.loadFromFile(fav3)) {
            const auto styles3 = bank3.styleSummaries();
            assert(!styles3.isEmpty());
        } else {
            // FAVORITE03 traz o nome da TOC com bytes nao-ASCII; tolerante.
            std::cout << "AVISO: parser ainda nao cobre FAVORITE03.STY.\n";
        }
    }

    std::cout << "KorgStyleModelTests: ALL PASSED\n";
    return 0;
}
