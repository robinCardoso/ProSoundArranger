#pragma once

#include "core/SetStyleImporter.hpp"
#include "midi/MidiSecurityTypes.hpp"

#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

namespace prosound::core {

/// Drive/volume candidato a receber/enviar bancos (KORG em modo USB = drive de massa).
struct UsbTransferDrive {
    QString rootPath;       ///< "E:/" (ou pasta fake em testes)
    QString label;          ///< "E:" ou nome da pasta
    qint64 bytesFree{0};
    qint64 bytesTotal{0};   ///< tamanho total do volume (p/ conferir no dialog)
    bool isRemovable{false}; ///< DRIVE_REMOVABLE (so estes entram na lista real)
    bool looksLikeKorg{false}; ///< tem pasta *.SET (case-insensitive) ou STYLE/ na raiz
};

/// Banco .STY encontrado no drive do KORG (dentro de um *.SET/STYLE/).
struct UsbDriveBank {
    QString setFolderName; ///< "MeuSet.SET" (vazio se o .STY estava na propria raiz do SET)
    QString styFileName;   ///< "FAVORITE01.STY"
    QString styFilePath;   ///< caminho absoluto no drive
    QString bankName;      ///< "FAVORITE01"
    int styleCount{0};     ///< styleSummaries().size()
    bool readable{false};
};

enum class CopyConflict { Ask, Overwrite, KeepBoth, Cancel };

struct TransferResult {
    bool ok{false};
    bool canceled{false};
    bool conflict{false};  ///< true quando CopyConflict::Ask e o destino ja existe
    QString error;         ///< mensagem pt-BR pronta para a UI (quando !ok)
    QString finalFileName; ///< nome final gravado (ex.: "FAVORITE01 (2).STY")
    qint64 bytesCopied{0};
};

// ---- regras puras (testaveis sem hardware) ----
bool transferMustAbort(bool canTransferNow, bool driveStillPresent); ///< true => aborta copia (LIVE/play/modo mudou ou drive sumiu)
bool canTransfer(midi::OperationMode mode, bool korgPlaying, bool corePlaying, bool midiFilePlaying);
bool isValidSetFolderName(const QString& name);
bool isValidBankFileName(const QString& name);
QString setFolderNameWithSuffix(const QString& raw); ///< acrescenta ".SET" se faltar; NAO troca caracteres
QString setFolderNameError(const QString& name);     ///< vazio = valido; senao motivo (R6: rejeita, nao sanitiza)
QString nextFreeName(const QString& dirPath, const QString& baseName, const QString& ext);

// ---- drives ----
UsbTransferDrive describeDrive(const QString& rootPath);
QList<UsbTransferDrive> listUsbDrives();          ///< volumes elegiveis (removiveis ou com cara de KORG)
QList<UsbTransferDrive> findKorgDriveCandidates(); ///< somente os que parecem KORG (*.SET ou STYLE/)

// ---- bancos no drive ----
QList<UsbDriveBank> scanDriveBanks(const QString& driveRoot);

// ---- enviar (sistema -> drive) ----
/// Resolve o caminho final de destino (sem tocar o disco alem de ler pastas).
/// Retorna vazio se o nome de SET/arquivo for invalido ou o drive nao existir.
QString driveDestinationPath(const QString& driveRoot, const QString& destSetName, const QString& destFileName);

/// Copia um banco .STY para <driveRoot>/<destSetName>/STYLE/<destFileName> (atomico).
/// conflict: Ask -> se o destino existe devolve {conflict=true}; Overwrite/KeepBoth/Cancel aplicados.
TransferResult sendBankToDrive(const QString& srcBankPath,
                               const QString& driveRoot,
                               const QString& destSetName,
                               const QString& destFileName,
                               CopyConflict conflict,
                               const std::function<void(qint64, qint64)>& onProgress = {},
                               const std::function<bool()>& isCanceled = {},
                               const std::function<bool()>& shouldAbort = {},
                               const std::function<qint64()>& freeBytes = {});

// ---- receber (drive -> sistema) ----
struct ReceiveOptions {
    int userIndex{0};   ///< 0..9  (U1..U10)
    int slotIndex{0};   ///< 0..15 (Slot 1..16)
    QString projectRoot; ///< vazio = QDir::currentPath(); testes usam temp
    bool backupBeforeOverwrite{true};
    CopyConflict conflict{CopyConflict::Ask};
    std::function<SlotConflictAction(int slotIndex, const QString& existingFile)> onConflict; ///< p/ Ask
    std::function<void(qint64, qint64)> onProgress;
    std::function<bool()> isCanceled;
    std::function<bool()> shouldAbort;
    QStringList* failedNames{nullptr}; ///< saida: styleName dos itens que falharam (origem ausente / copia)
};

/// Fase 1 (estilo a estilo): importa os estilos selecionados do banco do drive para
/// <project>/imports/styles/user_<U+1>/slot_<S+1>/ via SetStyleImporter (com backup/KeepBoth/atomico).
/// selected vazio = todos os estilos do banco.
QList<ImportedStyleEntry> receiveBankFromDrive(const UsbDriveBank& bank,
                                               const QList<SetStyleEntry>& selected,
                                               const ReceiveOptions& opt);

/// Substitui o conteudo de um item existente na posicao (mantem o nome do arquivo-alvo):
/// copia srcStyPath -> <slot>/<targetFileName> (atomico), faz backup datado e atualiza .meta.json.
TransferResult replaceStyleFromDrive(const QString& srcStyPath,
                                     int srcInternalIndex,
                                     const QString& srcStyleName,
                                     const QString& srcBankName,
                                     int srcBpm,
                                     int userIndex,
                                     int slotIndex,
                                     const QString& targetFileName,
                                     const QString& projectRoot,
                                     const std::function<void(qint64, qint64)>& onProgress = {},
                                     const std::function<bool()>& isCanceled = {},
                                     const std::function<bool()>& shouldAbort = {});

} // namespace prosound::core
