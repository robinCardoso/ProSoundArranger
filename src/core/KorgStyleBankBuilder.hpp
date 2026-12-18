#pragma once

#include "core/KorgUsbTransfer.hpp"

#include <QByteArray>
#include <QList>
#include <QString>

namespace prosound::core {

/// Um ritmo de origem para montar o banco novo: arquivo .STY e o indice na TOC.
struct StyleSource {
    QString styPath;         ///< arquivo .STY de origem (banco ou slot)
    int internalIndex{0};    ///< indice da TOC na origem (objectType == 2)
};

/// Monta um .STY (KORF) novo so com os ritmos escolhidos, na ordem da lista (P-USB.6).
/// Copia o chunk de cada ritmo byte a byte (payload comprimido autocontido) e reconstroi
/// apenas o esqueleto do container (TOC + xref). Valida reabrindo o arquivo. Sem fallback.
class KorgStyleBankBuilder {
public:
    /// Pa700: 24 bancos x 48 posicoes = 1.152 localizacoes (spec KORG); manual de midia
    /// mostra "BANKxx.STY 1-1 ... 1-48". Limite por banco = 48.
    static constexpr int kMaxStylesPerBank = 48;

    /// Monta em memoria. out = bytes do .STY novo; err = motivo (pt-BR) quando false.
    static bool buildToMemory(const QList<StyleSource>& sources, QByteArray* out, QString* err);

    /// Monta e grava em outPath (atomico: .part -> rename). Valida antes de publicar.
    static TransferResult build(const QList<StyleSource>& sources,
                                const QString& outPath,
                                int maxStyles = kMaxStylesPerBank);
};

} // namespace prosound::core
