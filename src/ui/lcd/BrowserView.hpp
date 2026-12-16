#pragma once

#include <QStringList>
#include <QWidget>
#include <array>
#include <QList>

class QLabel;
class QPushButton;

namespace prosound::ui {

/// Reusable 3-column LCD browser for Style Browser and Sound Browser.
/// Supports 10 top tabs, 16 side banks/families (8 left + 8 right),
/// and compact infinite pagination (< 1 2 3 4 >) with 8 slots per page.
class BrowserView : public QWidget {
    Q_OBJECT

public:
    explicit BrowserView(const QStringList& topTabs,
                         const QStringList& sideNames16,
                         const QStringList& initialItems,
                         const QString& accentColor,
                         const QString& bankTextColor,
                         QWidget* parent = nullptr);

    void setItems(const QStringList& allItems);
    void setBankNames(const QStringList& bankNames);
    void setTargetContextLabel(const QString& label);
    void setImportSetVisible(bool visible);
    void setCreateEditSaveVisible(bool visible);
    // Habilita/desabilita abas (U1..U10) e slots laterais (1..16) conforme
    // estejam vazios. Vazio => sem clique + visual apagado (opacidade).
    void setCategoryEnabled(int index, bool enabled);
    void setBankEnabled(int index, bool enabled);
    int currentCategoryIndex() const noexcept { return currentCategory_; }
    int currentBankIndex() const noexcept { return currentBank_; }

signals:
    void categorySelected(int categoryIndex);
    void bankSelected(int bankIndex);
    void itemSelected(int bankIndex, int absoluteSlotIndex);
    void createRequested(int bankIndex, int absoluteSlotIndex);
    void editRequested(int bankIndex, int absoluteSlotIndex);
    void renameRequested(int bankIndex, int absoluteSlotIndex);
    void deleteRequested(int bankIndex, int absoluteSlotIndex);
    void saveRequested();
    void backRequested();
    void importSetRequested();
    void promoteRequested(int bankIndex, int absoluteSlotIndex);

private:
    void updatePageDisplay();

    QStringList allItems_;
    std::array<QPushButton*, 8> slotButtons_{};
    std::array<QPushButton*, 16> bankButtons_{};
    QList<QPushButton*> catButtons_;
    std::array<QPushButton*, 4> pageButtons_{};
    QLabel* pageInfoLabel_{nullptr};
    QLabel* targetContextLabel_{nullptr};
    QPushButton* importSetButton_{nullptr};
    QPushButton* promoteButton_{nullptr};
    QList<QPushButton*> createEditSaveButtons_;
    int currentCategory_{0};
    int currentBank_{0};
    int currentPage_{0};
    int selectedAbsSlot_{0};
};

} // namespace prosound::ui
