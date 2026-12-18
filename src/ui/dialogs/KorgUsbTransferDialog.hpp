#pragma once

#include "core/KorgStyleBankBuilder.hpp"
#include "core/KorgUsbTransfer.hpp"

#include <QDialog>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

#include <atomic>
#include <functional>

class QComboBox;
class QLabel;
class QListWidget;
class QLineEdit;
class QRadioButton;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QThread;
class QTimer;

namespace prosound::ui {

/// Dialog "KORG USB — ENVIAR / RECEBER RITMO" (P-USB.3).
/// Somente copia de arquivo (drive USB do KORG em modo mass storage); sem MIDI/SysEx.
class KorgUsbTransferDialog : public QDialog {
    Q_OBJECT

public:
    enum class Mode { None, Send, Receive, Replace };

    /// Pre-preenchimento (usado pelo atalho do Style Play — P-USB.3b).
    struct Prefill {
        Mode mode{Mode::None};
        int userIndex{-1};     ///< 0..9 (Receber)
        int slotIndex{-1};     ///< 0..15 (Receber)
        int absSlot{-1};       ///< posicao na lista (Receber substituir)
        QString styleFilePath; ///< arquivo do slot selecionado (Enviar: banco inteiro)
        QString bankName;      ///< meta.bankName (ex.: FAVORITE01)
        QString styleName;     ///< meta.styleName (ex.: Ballada 2)
        int internalIndex{-1};
    };

    KorgUsbTransferDialog(const std::function<bool()>& canTransferNow,
                          const std::function<QString()>& blockReason,
                          const QString& projectRoot,
                          const QStringList& driveRootsOverride,
                          const Prefill& prefill,
                          QWidget* parent = nullptr);
    ~KorgUsbTransferDialog() override;

signals:
    void browserRefreshRequested(int userIndex, int slotIndex);
    void itemReplaced(int userIndex, int slotIndex, int absSlot);

protected:
    void reject() override;

private:
    struct SendItem {
        QString filePath;
        QString name;      ///< meta.styleName (fallback: completeBaseName)
        int internalIndex{0};
    };
    QList<SendItem> sendItems_;

    struct BankSource {
        QString path;
        QString name;     ///< "FAVORITE01.STY"
        int styleCount{0};
    };

    void buildHomePage();
    void buildSendPage();
    void buildRecvPage();
    void buildProgressPage();
    void buildDonePage();

    void showPage(int page);
    void refreshLockState();
    void refreshDrives();
    void refreshSendSets();
    void refreshProjectBanks();
    void refreshSendOrigin();
    void reloadSendItems();
    void updateSendMode();
    void updateSendCounter();
    QList<core::StyleSource> selectedSendSources() const;
    bool validateSendSelection(QString* err) const;
    void refreshSendButtons();
    void resizeToContent();
    void updateSendDestDefault();
    void validateSendDestName();
    bool sendDestEdited_{false};
    void refreshRecvBanks();
    void refreshRecvSlots();
    void onSendClicked();
    void onRecvClicked();
    void onReplaceClicked();
    void applyReplaceMode();
    void populateReplaceList();
    void onWorkerDoneReplace(const core::TransferResult& r, int userIdx, int slotIdx, int absSlot,
                             const QString& targetName);
    void onWorkerDoneSend(const core::TransferResult& r, const QString& setFolder);
    void onWorkerDoneReceive(int importedCount, const QStringList& names, const QStringList& failed,
                             int userIdx, int slotIdx, const QString& slotName, bool canceled);
    void finishWorker();
    void recordInterruptReason(bool interrupted);

    // callbacks do MainWindow
    std::function<bool()> canTransferNow_;
    std::function<QString()> blockReason_;

    QString projectRoot_;
    QStringList driveRootsOverride_;
    Prefill prefill_;

    QList<core::UsbTransferDrive> drives_;
    QList<BankSource> projectBanks_;
    QList<core::UsbDriveBank> recvBanks_;
    QList<QList<core::SetStyleEntry>> recvBankEntries_;

    QStackedWidget* stack_{nullptr};

    // Home
    QPushButton* homeSendBtn_{nullptr};
    QPushButton* homeRecvBtn_{nullptr};
    QPushButton* homeCloseBtn_{nullptr};
    QLabel* homeStatusLabel_{nullptr};

    // Enviar (P-USB.6: 3 modos)
    QRadioButton* sendModeSingle_{nullptr};
    QRadioButton* sendModeMulti_{nullptr};
    QRadioButton* sendModeAll_{nullptr};
    QComboBox* sendUserCombo_{nullptr};
    QComboBox* sendSlotCombo_{nullptr};
    QListWidget* sendRhythmList_{nullptr};
    QLabel* sendOriginLabel_{nullptr};
    QLabel* sendSingleHint_{nullptr};
    QLabel* titleLabel_{nullptr};
    QLabel* sendCountLabel_{nullptr};
    QLineEdit* sendDestNameEdit_{nullptr};
    QLabel* sendInfoLabel_{nullptr};
    QComboBox* sendDriveCombo_{nullptr};
    QPushButton* sendRefreshDrivesBtn_{nullptr};
    QComboBox* sendSetCombo_{nullptr};
    QPushButton* sendNewSetBtn_{nullptr};
    QPushButton* sendStartBtn_{nullptr};
    QPushButton* sendBackBtn_{nullptr};
    QLabel* sendErrorLabel_{nullptr};

    // Receber
    QLabel* recvInfoLabel_{nullptr};
    QComboBox* recvDriveCombo_{nullptr};
    QPushButton* recvRefreshDrivesBtn_{nullptr};
    QListWidget* recvBanksList_{nullptr};
    QComboBox* recvUserCombo_{nullptr};
    QComboBox* recvSlotCombo_{nullptr};
    QPushButton* recvStartBtn_{nullptr};
    QPushButton* recvBackBtn_{nullptr};
    QLabel* recvErrorLabel_{nullptr};

    // Progresso / Done
    QLabel* progressLabel_{nullptr};
    QProgressBar* progressBar_{nullptr};
    QPushButton* progressCancelBtn_{nullptr};
    QLabel* doneLabel_{nullptr};
    QPushButton* doneCloseBtn_{nullptr};

    QTimer* lockTimer_{nullptr};
    QThread* worker_{nullptr};
    std::atomic<bool> cancelRequested_{false};
    std::atomic<bool> abortRequested_{false};
    bool busy_{false};
    int lastPageBeforeProgress_{0};
    bool replaceMode_{false};
    QString activeDriveRoot_;
    QString abortReason_;
    QList<QPair<int, int>> replaceChoices_; ///< (bankIdx, entryIdx) por item da lista de substituicao
};

} // namespace prosound::ui
