#pragma once

#include "core/KorgStyleModel.hpp"

#include <QString>
#include <QStringList>
#include <QVector>

namespace prosound::core {

class KorgMidiStylePlayer;

struct StyleSlotEntry {
    QString displayName;
    QString filePath;
    int absSlot{0};
};

struct StyleMetaInfo {
    QString bankName;
    QString styleName;
    int internalIndex{0};
};

/// Controller puro (sem QWidget) para listar, resolver caminhos, ler metadados e
/// excluir ritmos .STY na estrutura imports/styles/user_<U>/slot_<S>/.
class StyleBrowserController {
public:
    StyleBrowserController() = default;

    /// Retorna o diretório do slot: <rootDir>/user_<U>/slot_<S> (1-based).
    static QString slotDirectory(const QString& rootDir, int userIdx, int slotIdx);

    /// Resolve o caminho do .STY correspondente a absSlot dentro de user_<U>/slot_<S>.
    static QString slotStylePath(const QString& rootDir, int userIdx, int slotIdx, int absSlot);

    /// Lista todos os .STY válidos em user_<U>/slot_<S>/ na ordem alfabética.
    static QVector<StyleSlotEntry> listSlotStyles(const QString& rootDir, int userIdx, int slotIdx);

    /// Verifica se há pelo menos um .STY em user_<U>/slot_<S>/.
    static bool hasStylesInSlot(const QString& rootDir, int userIdx, int slotIdx);

    /// Verifica se há pelo menos um .STY em qualquer slot (0..15) de user_<U>.
    static bool hasStylesInUser(const QString& rootDir, int userIdx);

    /// Remove o .STY (e .meta.json, se existir) na posição absSlot de user_<U>/slot_<S>/.
    static bool deleteSlotStyle(const QString& rootDir, int userIdx, int slotIdx, int absSlot);

    /// Lê os metadados de <styFilePath>.meta.json (se existir).
    static StyleMetaInfo readStyleMeta(const QString& styFilePath, int defaultInternalIndex = 0);

    /// Faz o parsing do .STY e configura o KorgMidiStylePlayer. Não altera UI.
    static bool loadStyleDocument(const QString& styFilePath,
                                  int internalIndex,
                                  KorgMidiStylePlayer* player,
                                  KorgStyleDocument& outDoc);
};

} // namespace prosound::core
