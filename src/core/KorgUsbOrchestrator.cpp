#include "core/KorgUsbOrchestrator.hpp"

#include "core/KorgUsbTransfer.hpp"
#include "core/StyleBrowserController.hpp"

namespace prosound::core {

bool KorgUsbOrchestrator::canTransferNow(midi::OperationMode mode,
                                         bool korgPlaying,
                                         bool corePlaying,
                                         bool filePlaying) noexcept {
    return canTransfer(mode, korgPlaying, corePlaying, filePlaying);
}

QString KorgUsbOrchestrator::blockReason(midi::OperationMode mode) {
    if (mode != midi::OperationMode::Laboratory) {
        return QStringLiteral("Indisponivel em LIVE - mude para LAB.");
    }
    return QStringLiteral("De STOP antes de transferir (ritmo tocando).");
}

KorgUsbSelectionPrefill KorgUsbOrchestrator::buildSelectionPrefill(const QString& styRoot,
                                                                   int userIdx,
                                                                   int slotIdx,
                                                                   int absSlot,
                                                                   bool send) {
    KorgUsbSelectionPrefill pf;
    const QString path = StyleBrowserController::slotStylePath(styRoot, userIdx, slotIdx, absSlot);
    if (path.isEmpty()) {
        return pf;
    }
    const auto meta = StyleBrowserController::readStyleMeta(path, -1);
    pf.valid = true;
    pf.send = send;
    pf.userIndex = userIdx;
    pf.slotIndex = slotIdx;
    pf.absSlot = absSlot;
    pf.styleFilePath = path;
    pf.bankName = meta.bankName;
    pf.styleName = meta.styleName;
    pf.internalIndex = meta.internalIndex;
    return pf;
}

} // namespace prosound::core
