#pragma once

#include "midi/MidiSecurityTypes.hpp"

#include <QList>
#include <QString>
#include <functional>

namespace prosound::core {

struct SetStyleEntry {
    QString bankName;
    QString styleName;
    QString sourceFilePath;
    int internalIndex{0};
    int bpm{0}; ///< 0 = não lido
    QString variationsSummary{QStringLiteral("não lidas")};
};

struct SetBankInfo {
    QString bankName;
    QList<SetStyleEntry> styles;
};

struct ImportedStyleEntry {
    int slotIndex{0};
    int internalIndex{0};
    QString bankName;
    QString styleName;
    QString internalFilePath;
    int bpm{120};
    midi::MappingTrustStatus trustStatus{midi::MappingTrustStatus::Draft};
};

enum class SlotConflictAction {
    Overwrite,
    Skip,
    Cancel,
    KeepBoth  ///< grava "NOME (2).STY" (proximo livre) em vez de substituir
};

class SetStyleImporter {
public:
    /// Escaneia uma pasta .SET (subpasta STYLE/*.STY ou .STY na raiz) e retorna os banks encontrados.
    static QList<SetBankInfo> scanSetDirectory(const QString& setDirPath);

    /// Copia os estilos selecionados sequencialmente a partir de startSlot (0..15)
    /// para <projeto>/imports/styles/user_<N>/slot_<NN>_<arquivo>.STY.
    /// Novos estilos sempre nascem Draft. Se um slot já estiver ocupado, consulta onConflict.
    static QList<ImportedStyleEntry> importSelectedStyles(
        const QList<SetStyleEntry>& selected,
        int targetUserIndex,
        const QString& projectRootPath = QString(),
        int startSlot = 0,
        const std::function<SlotConflictAction(int slotIndex, const QString& existingFile)>& onConflict = nullptr,
        const QString& backupRootPath = QString(),
        const std::function<void(int done, int total)>& onProgress = nullptr,
        const std::function<bool()>& isCanceled = nullptr,
        QStringList* failedNames = nullptr);

    /// Carrega/salva os nomes das 16 categorias (Slot 1..16) de um banco U1..U10.
    static QStringList loadCategoryNames(int targetUserIndex, const QString& projectRootPath = QString());
    static bool saveCategoryName(int targetUserIndex, int slotIndex, const QString& name,
                                 const QString& projectRootPath = QString());
};

} // namespace prosound::core
