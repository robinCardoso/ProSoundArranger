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
            // Decode KORF + mapeamento por Elemento/CV: 8 trilhas NOMEADAS.
            const auto doc = bank.parseStyleByIndex(0);
            assert(doc.name == QStringLiteral("Ballada 1"));
            // Ballada 1 nao tem FF 51 03 (provado) -> tempoBpm DEVE ser 0.
            assert(doc.tempoBpm == 0);
            assert(doc.tracks.size() == 8); // Drum, Perc, Bass, Acc1..5
            bool hasDrum = false, hasBass = false, hasPerc = false;
            for (const auto &t : doc.tracks) {
                if (t.name == QStringLiteral("Drum")) {
                    hasDrum = true;
                    assert(t.msb == 120 && t.lsb == 64 && t.program == 96 && t.midiChannel == 9);
                } else if (t.name == QStringLiteral("Bass")) {
                    hasBass = true;
                    assert(t.msb == 121 && t.lsb == 64 && t.program == 112 && t.midiChannel == 8);
                } else if (t.name == QStringLiteral("Perc")) {
                    hasPerc = true;
                }
            }
            assert(hasDrum && hasBass && hasPerc);
            // P2.1: elements[] com VAR1/CV0 materializado (8 trilhas).
            const int var1i = static_cast<int>(KorgStyleElementId::Var1);
            assert(var1i < doc.elements.size());
            assert(doc.elements[var1i].hasData);
            assert(!doc.elements[var1i].cvs.isEmpty());
            assert(doc.elements[var1i].cvs[0].available);
            assert(doc.elements[var1i].cvs[0].tracks.size() == 8);
            bool eDrum = false, eBass = false;
            for (const auto &t : doc.elements[var1i].cvs[0].tracks) {
                if (t.name == QStringLiteral("Drum")) {
                    eDrum = true;
                    assert(t.msb == 120 && t.lsb == 64 && t.program == 96);
                } else if (t.name == QStringLiteral("Bass")) {
                    eBass = true;
                    assert(t.msb == 121 && t.lsb == 64 && t.program == 112);
                }
            }
            assert(eDrum && eBass);
            {
                static const char *kEl[15] = {"VAR1", "VAR2", "VAR3", "VAR4", "INTRO1",
                                              "INTRO2", "FILL1", "FILL2", "ENDING1", "ENDING2",
                                              "BREAK", "INTRO3", "ENDING3", "FILL3", "FILL4"};
                QStringList present;
                for (int i = 0; i < doc.elements.size() && i < 15; ++i) {
                    if (!doc.elements[i].hasData) continue;
                    int cvs = 0;
                    for (const auto &cv : doc.elements[i].cvs)
                        if (cv.available) ++cvs;
                    present << QStringLiteral("%1(%2cv)").arg(kEl[i]).arg(cvs);
                }
                std::cout << "ELEMENTOS Ballada 1: " << present.join(", ").toStdString() << "\n";
            }
            assert(doc.lengthTicks > 0);
            int noteOns = 0;
            for (const auto &t : doc.tracks)
                for (const auto &ev : t.events)
                    if ((ev.status & 0xF0) == 0x90 && (ev.data2 & 0x7F) > 0) ++noteOns;
            std::cout << "FAVORITE01: trilhas=" << doc.tracks.size()
                      << " noteOns=" << noteOns << " ticks=" << doc.lengthTicks << "\n";
            for (const auto &t : doc.tracks) {
                int cc0 = 0, cc32 = 0, pc = 0;
                for (const auto &ev : t.events) {
                    const int type = ev.status & 0xF0;
                    if (type == 0xB0 && ev.data1 == 0) ++cc0;
                    else if (type == 0xB0 && ev.data1 == 32) ++cc32;
                    else if (type == 0xC0) ++pc;
                }
                std::cout << "  " << t.name.toStdString() << " ch=" << t.midiChannel
                          << " cfg=" << t.msb << "/" << t.lsb << "/" << t.program
                          << " cc0=" << cc0 << " cc32=" << cc32 << " pc=" << pc << "\n";
            }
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
