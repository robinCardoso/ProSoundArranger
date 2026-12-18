#pragma once

#include "midi/MidiSecurityTypes.hpp"

#include <QString>

namespace prosound::core {

struct KorgUsbSelectionPrefill {
    bool valid{false};
    bool send{true};
    int userIndex{0};
    int slotIndex{0};
    int absSlot{0};
    QString styleFilePath;
    QString bankName;
    QString styleName;
    int internalIndex{-1};
};

/// Orquestrador puro (sem QWidget) para regras de bloqueio e preparação de
/// pré-preenchimento (Prefill) da transferência USB KORG.
class KorgUsbOrchestrator {
public:
    static bool canTransferNow(midi::OperationMode mode,
                               bool korgPlaying,
                               bool corePlaying,
                               bool filePlaying) noexcept;

    static QString blockReason(midi::OperationMode mode);

    static KorgUsbSelectionPrefill buildSelectionPrefill(const QString& styRoot,
                                                       int userIdx,
                                                       int slotIdx,
                                                       int absSlot,
                                                       bool send);
};

} // namespace prosound::core
