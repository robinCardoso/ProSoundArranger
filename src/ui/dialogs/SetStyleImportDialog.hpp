#pragma once

#include "core/SetStyleImporter.hpp"

#include <QDialog>
#include <QList>
#include <QString>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;

namespace prosound::ui {

struct BankImportBatch {
    int startSlot{0};
    QList<core::SetStyleEntry> styles;
};

class SetStyleImportDialog : public QDialog {
    Q_OBJECT

public:
    explicit SetStyleImportDialog(const QString& setFolderName,
                                  int targetUserIndex,
                                  const QList<core::SetBankInfo>& banks,
                                  QWidget* parent = nullptr);

    QList<core::SetStyleEntry> selectedStyles() const { return chosenStyles_; }
    QList<BankImportBatch> selectedBatches() const { return chosenBatches_; }
    int selectedUserIndex() const;
    int selectedStartSlot() const;

private slots:
    void onBankSelected(int row);
    void onImportAll();
    void onImportCurrentBank();
    void onImportChecked();

private:
    QList<core::SetBankInfo> banks_;
    QList<QList<bool>> checkedStates_;
    QList<int> bankStartSlots_;
    QList<core::SetStyleEntry> chosenStyles_;
    QList<BankImportBatch> chosenBatches_;
    QListWidget* bankList_{nullptr};
    QListWidget* styleList_{nullptr};
    QLabel* variationsLabel_{nullptr};
    QList<QCheckBox*> rowCheckBoxes_;
    QList<QComboBox*> rowSlotCombos_;
    QComboBox* targetUserCombo_{nullptr};
};

} // namespace prosound::ui
