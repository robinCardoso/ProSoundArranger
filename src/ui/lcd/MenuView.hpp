#pragma once

#include <QString>
#include <QWidget>
#include <vector>

class QComboBox;
class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;
class QStackedWidget;

namespace prosound::ui {

struct PackLibraryRow {
    QString libraryId;
    QString displayName;
    int presetCount{0};
    int targetUserIndex{0};
    int priority{0};
    bool available{true};
    bool isHardwareKorg{false};
};

class MenuView : public QWidget {
    Q_OBJECT

public:
    explicit MenuView(QWidget* parent = nullptr);

    void setImportStatus(const QString& statusText, const QString& colorHex);
    void setLoadingState(bool loading, const QString& fileName = QString{});
    void setLibraries(const std::vector<PackLibraryRow>& rows);

signals:
    void importSf2Requested(const QString& filePath, int targetUserIndex);
    void importKorgRequested(const QString& filePath, int targetUserIndex);
    void removeLibraryRequested(const QString& libraryId);
    void moveLibraryPriorityRequested(const QString& libraryId, int delta);
    void backRequested();

private:
    QString selectedLibraryId() const;

    QStackedWidget* stack_{nullptr};
    QLabel* statusLabel_{nullptr};
    QProgressBar* progressBar_{nullptr};
    QPushButton* importBtn_{nullptr};
    QPushButton* importKorgBtn_{nullptr};
    QPushButton* exportBtn_{nullptr};
    QComboBox* targetUserCombo_{nullptr};
    QListWidget* libraryList_{nullptr};
    QPushButton* prioUpBtn_{nullptr};
    QPushButton* prioDownBtn_{nullptr};
    QPushButton* removeLibBtn_{nullptr};
};

} // namespace prosound::ui
