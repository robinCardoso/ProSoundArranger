#include "ui/lcd/MidiPlayerView.hpp"
#include "core/MidiLibraryManager.hpp"

#include <QApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSlider>
#include <QTabWidget>
#include <QTextEdit>
#include <QVBoxLayout>

namespace prosound::ui {

MidiPlayerView::MidiPlayerView(QWidget* parent)
    : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(6);

    // Top: Transport bar
    auto* transportBox = new QFrame(this);
    transportBox->setStyleSheet("QFrame { background-color: #14181f; border: 1px solid #262e3d; border-radius: 6px; }");
    auto* tLayout = new QHBoxLayout(transportBox);
    tLayout->setContentsMargins(8, 6, 8, 6);
    tLayout->setSpacing(6);

    const QString btnStyle = "QPushButton { background-color: #1c2026; border: 1px solid #3e4552; border-radius: 4px; font-size: 11px; font-weight: bold; padding: 5px 10px; color: #e6e8ec; } QPushButton:hover { background-color: #2b313b; }";

    auto* rewBtn = new QPushButton("<<", transportBox);
    playBtn_ = new QPushButton("Play", transportBox);
    playBtn_->setStyleSheet("QPushButton { background-color: #2e7d32; border: 1px solid #66bb6a; border-radius: 4px; font-size: 11px; font-weight: bold; padding: 5px 12px; color: #ffffff; }");
    pauseBtn_ = new QPushButton("Pause", transportBox);
    stopBtn_ = new QPushButton("Stop", transportBox);
    stopBtn_->setStyleSheet("QPushButton { background-color: #7f1d1d; border: 1px solid #ef5350; border-radius: 4px; font-size: 11px; font-weight: bold; padding: 5px 10px; color: #ffffff; }");
    auto* fwdBtn = new QPushButton(">>", transportBox);

    rewBtn->setStyleSheet(btnStyle);
    pauseBtn_->setStyleSheet(btnStyle);
    fwdBtn->setStyleSheet(btnStyle);

    progressSlider_ = new QSlider(Qt::Horizontal, transportBox);
    progressSlider_->setRange(0, 100);
    progressSlider_->setStyleSheet("QSlider::groove:horizontal { height: 6px; background: #1e2430; border-radius: 3px; } QSlider::handle:horizontal { width: 12px; margin: -3px 0; background: #4fc3f7; border-radius: 6px; }");

    timeLabel_ = new QLabel("00:00 / 00:00", transportBox);
    timeLabel_->setStyleSheet("font-size: 11px; color: #b0bec5; border: none;");
    bpmLabel_ = new QLabel("120 BPM  |  TR: 0", transportBox);
    bpmLabel_->setStyleSheet("font-size: 11px; font-weight: bold; color: #ffb74d; border: none;");

    connect(playBtn_, &QPushButton::clicked, this, [this]() {
        const QString path = selectedMidiPath();
        if (!path.isEmpty()) emit playFileRequested(path);
    });
    connect(pauseBtn_, &QPushButton::clicked, this, &MidiPlayerView::pauseRequested);
    connect(stopBtn_, &QPushButton::clicked, this, &MidiPlayerView::stopRequested);
    connect(progressSlider_, &QSlider::sliderReleased, this, [this]() {
        emit seekRequested(static_cast<double>(progressSlider_->value()) / 100.0);
    });

    tLayout->addWidget(rewBtn);
    tLayout->addWidget(playBtn_);
    tLayout->addWidget(pauseBtn_);
    tLayout->addWidget(stopBtn_);
    tLayout->addWidget(fwdBtn);
    tLayout->addWidget(progressSlider_, 1);
    tLayout->addWidget(timeLabel_);
    tLayout->addWidget(bpmLabel_);
    root->addWidget(transportBox);

    // Center: Left (Songs / Setlist) + Right (Lyrics)
    auto* centerRow = new QHBoxLayout();
    centerRow->setSpacing(6);

    auto* leftBox = new QFrame(this);
    leftBox->setStyleSheet("QFrame { background-color: #14181f; border: 1px solid #262e3d; border-radius: 6px; }");
    auto* leftLayout = new QVBoxLayout(leftBox);
    leftLayout->setContentsMargins(6, 6, 6, 6);
    leftLayout->setSpacing(4);

    listTabs_ = new QTabWidget(leftBox);
    listTabs_->setStyleSheet(
        "QTabWidget::pane { border: 1px solid #262e3d; background: #11141b; }"
        "QTabBar::tab { background: #1c2026; color: #90a4ae; padding: 5px 12px; border: 1px solid #262e3d; }"
        "QTabBar::tab:selected { background: #1e3a5f; color: #ffffff; font-weight: bold; }");

    const QString listStyle = "QListWidget { background: #11141b; border: none; color: #e6e8ec; font-size: 11px; } QListWidget::item { padding: 5px; } QListWidget::item:selected { background: #1e3a5f; }";
    songsList_ = new QListWidget(listTabs_);
    songsList_->setStyleSheet(listStyle);
    songsList_->addItem("Nenhuma música MIDI carregada");

    auto* setlistTab = new QWidget(listTabs_);
    auto* setlistTabLayout = new QVBoxLayout(setlistTab);
    setlistTabLayout->setContentsMargins(2, 4, 2, 2);
    setlistTabLayout->setSpacing(4);

    auto* setlistTopRow = new QHBoxLayout();
    setlistTopRow->setSpacing(4);
    setlistPillsContainer_ = new QWidget(setlistTab);
    setlistPillsLayout_ = new QHBoxLayout(setlistPillsContainer_);
    setlistPillsLayout_->setContentsMargins(0, 0, 0, 0);
    setlistPillsLayout_->setSpacing(4);
    auto* newSlBtn = new QPushButton("Nova", setlistTab);
    auto* renSlBtn = new QPushButton("Ren.", setlistTab);
    auto* delSlBtn = new QPushButton("Excl.", setlistTab);
    for (auto* b : {newSlBtn, renSlBtn, delSlBtn}) {
        b->setStyleSheet(btnStyle);
    }
    setlistTopRow->addWidget(setlistPillsContainer_, 1);
    setlistTopRow->addWidget(newSlBtn);
    setlistTopRow->addWidget(renSlBtn);
    setlistTopRow->addWidget(delSlBtn);
    setlistTabLayout->addLayout(setlistTopRow);

    setlistList_ = new QListWidget(setlistTab);
    setlistList_->setStyleSheet(listStyle);
    setlistList_->addItem("Setlist vazia");
    setlistTabLayout->addWidget(setlistList_, 1);

    listTabs_->addTab(songsList_, "Músicas");
    listTabs_->addTab(setlistTab, "Setlist");
    leftLayout->addWidget(listTabs_, 1);

    connect(songsList_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        const QString p = item ? item->data(Qt::UserRole).toString() : QString{};
        if (!p.isEmpty()) emit midiFileSelected(p);
    });
    connect(setlistList_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        const QString p = item ? item->data(Qt::UserRole).toString() : QString{};
        if (!p.isEmpty()) emit midiFileSelected(p);
    });

    auto* setlistActions = new QHBoxLayout();
    setlistActions->setSpacing(4);
    auto* addSetlistBtn = new QPushButton("+ Add", leftBox);
    auto* upSetlistBtn = new QPushButton("↑", leftBox);
    auto* downSetlistBtn = new QPushButton("↓", leftBox);
    auto* removeSetlistBtn = new QPushButton("Remover", leftBox);
    for (auto* b : {addSetlistBtn, upSetlistBtn, downSetlistBtn, removeSetlistBtn}) {
        b->setStyleSheet(btnStyle);
        setlistActions->addWidget(b);
    }
    leftLayout->addLayout(setlistActions);
    centerRow->addWidget(leftBox, 1);

    connect(newSlBtn, &QPushButton::clicked, this, [this]() {
        if (!libraryManager_) return;
        bool ok = false;
        const QString name = QInputDialog::getText(QApplication::activeWindow(), "Nova Setlist", "Nome da setlist:", QLineEdit::Normal, QString{}, &ok);
        if (ok && !name.trimmed().isEmpty()) {
            currentSetlistIdx_ = libraryManager_->createSetlist(name.trimmed().toStdString());
            refreshLibraryAndSetlists();
        }
    });
    connect(renSlBtn, &QPushButton::clicked, this, [this]() {
        if (!libraryManager_ || currentSetlistIdx_ < 0 ||
            static_cast<std::size_t>(currentSetlistIdx_) >= libraryManager_->setlists().size()) return;
        bool ok = false;
        const QString curName = QString::fromStdString(libraryManager_->setlists()[static_cast<std::size_t>(currentSetlistIdx_)].name);
        const QString name = QInputDialog::getText(QApplication::activeWindow(), "Renomear Setlist", "Novo nome:", QLineEdit::Normal, curName, &ok);
        if (ok && !name.trimmed().isEmpty()) {
            libraryManager_->renameSetlist(currentSetlistIdx_, name.trimmed().toStdString());
            refreshLibraryAndSetlists();
        }
    });
    connect(delSlBtn, &QPushButton::clicked, this, [this]() {
        if (!libraryManager_ || currentSetlistIdx_ < 0) return;
        libraryManager_->removeSetlist(currentSetlistIdx_);
        currentSetlistIdx_ = 0;
        refreshLibraryAndSetlists();
    });

    connect(addSetlistBtn, &QPushButton::clicked, this, [this]() {
        auto* item = songsList_->currentItem();
        if (!item || item->data(Qt::UserRole).toString().isEmpty()) return;
        const std::string path = item->data(Qt::UserRole).toString().toStdString();
        if (libraryManager_) {
            if (currentSetlistIdx_ < 0 || static_cast<std::size_t>(currentSetlistIdx_) >= libraryManager_->setlists().size()) {
                currentSetlistIdx_ = libraryManager_->createSetlist("Setlist 1");
            }
            if (!libraryManager_->addSongToSetlist(currentSetlistIdx_, path)) {
                QMessageBox::information(QApplication::activeWindow(), "Setlist", "Esta música já está nesta setlist.");
                return;
            }
            refreshLibraryAndSetlists();
        }
    });
    connect(upSetlistBtn, &QPushButton::clicked, this, [this]() {
        const int row = setlistList_->currentRow();
        if (libraryManager_ && currentSetlistIdx_ >= 0 && row > 0) {
            libraryManager_->moveSongInSetlist(currentSetlistIdx_, row, row - 1);
            refreshLibraryAndSetlists();
            setlistList_->setCurrentRow(row - 1);
        }
    });
    connect(downSetlistBtn, &QPushButton::clicked, this, [this]() {
        const int row = setlistList_->currentRow();
        if (libraryManager_ && currentSetlistIdx_ >= 0 && row >= 0 && row < setlistList_->count() - 1) {
            libraryManager_->moveSongInSetlist(currentSetlistIdx_, row, row + 1);
            refreshLibraryAndSetlists();
            setlistList_->setCurrentRow(row + 1);
        }
    });
    connect(removeSetlistBtn, &QPushButton::clicked, this, [this]() {
        if (!libraryManager_) return;
        if (listTabs_->currentIndex() == 0) {
            auto* item = songsList_->currentItem();
            if (item && !item->data(Qt::UserRole).toString().isEmpty()) {
                libraryManager_->removeSongFromLibrary(item->data(Qt::UserRole).toString().toStdString());
                refreshLibraryAndSetlists();
            }
        } else if (currentSetlistIdx_ >= 0) {
            const int row = setlistList_->currentRow();
            if (row >= 0) {
                libraryManager_->removeSongFromSetlist(currentSetlistIdx_, row);
                refreshLibraryAndSetlists();
            }
        }
    });

    auto* rightBox = new QFrame(this);
    rightBox->setStyleSheet("QFrame { background-color: #14181f; border: 1px solid #262e3d; border-radius: 6px; }");
    auto* rightLayout = new QVBoxLayout(rightBox);
    rightLayout->setContentsMargins(8, 6, 8, 6);
    rightLayout->setSpacing(4);

    auto* lyricsTitle = new QLabel("Letra (Lyrics)", rightBox);
    lyricsTitle->setStyleSheet("font-size: 12px; font-weight: bold; color: #4fc3f7; border: none;");
    rightLayout->addWidget(lyricsTitle);

    lyricsView_ = new QTextEdit(rightBox);
    lyricsView_->setReadOnly(true);
    lyricsView_->setPlainText("A letra da música MIDI (.mid / .kar) será exibida aqui durante a reprodução.");
    lyricsView_->setStyleSheet("QTextEdit { background: #11141b; border: 1px solid #262e3d; border-radius: 4px; color: #e6e8ec; font-size: 13px; padding: 8px; }");
    rightLayout->addWidget(lyricsView_, 1);
    centerRow->addWidget(rightBox, 1);

    root->addLayout(centerRow, 1);

    // Bottom: Load, Save Setlist, Back
    auto* bottomRow = new QHBoxLayout();
    bottomRow->setSpacing(6);
    auto* loadBtn = new QPushButton("Carregar .mid...", this);
    loadBtn->setStyleSheet("QPushButton { background-color: #2e7d32; border: 1px solid #66bb6a; border-radius: 4px; font-size: 11px; font-weight: bold; padding: 6px 12px; color: #ffffff; }");
    auto* saveSetlistBtn = new QPushButton("Salvar Setlist", this);
    saveSetlistBtn->setStyleSheet(btnStyle);
    auto* backBtn = new QPushButton("Voltar", this);
    backBtn->setStyleSheet("QPushButton { background-color: #1976d2; border: 1px solid #42a5f5; border-radius: 4px; font-size: 11px; font-weight: bold; padding: 6px 14px; color: #ffffff; }");

    connect(loadBtn, &QPushButton::clicked, this, [this]() {
        const QStringList paths = QFileDialog::getOpenFileNames(
            QApplication::activeWindow(), "Carregar Arquivos MIDI", QString{}, "MIDI (*.mid *.midi *.kar)");
        if (paths.isEmpty()) return;
        if (libraryManager_) {
            for (const QString& path : paths) {
                libraryManager_->addSongToLibrary(path.toStdString());
            }
            refreshLibraryAndSetlists();
        }
        emit loadMidiRequested();
    });
    connect(backBtn, &QPushButton::clicked, this, &MidiPlayerView::backRequested);

    auto* outLabel = new QLabel("Saída:", this);
    outLabel->setObjectName("playerTargetLabel");
    sf2OutBtn_ = new QPushButton("SF2 Interno", this);
    sf2OutBtn_->setCheckable(true);
    sf2OutBtn_->setChecked(true);
    sf2OutBtn_->setObjectName("playerTargetBtn");
    korgOutBtn_ = new QPushButton("Korg MIDI Out", this);
    korgOutBtn_->setCheckable(true);
    korgOutBtn_->setObjectName("playerTargetBtn");

    connect(sf2OutBtn_, &QPushButton::clicked, this, [this]() {
        sf2OutBtn_->setChecked(true);
        korgOutBtn_->setChecked(false);
        emit outputTargetSelected(0);
    });
    connect(korgOutBtn_, &QPushButton::clicked, this, [this]() {
        sf2OutBtn_->setChecked(false);
        korgOutBtn_->setChecked(true);
        emit outputTargetSelected(1);
    });

    bottomRow->addWidget(loadBtn);
    bottomRow->addWidget(saveSetlistBtn);
    bottomRow->addSpacing(8);
    bottomRow->addWidget(outLabel);
    bottomRow->addWidget(sf2OutBtn_);
    bottomRow->addWidget(korgOutBtn_);
    bottomRow->addStretch(1);
    bottomRow->addWidget(backBtn);
    root->addLayout(bottomRow);
}

void MidiPlayerView::setOutputTargetState(int targetIndex) {
    if (sf2OutBtn_) {
        sf2OutBtn_->blockSignals(true);
        sf2OutBtn_->setChecked(targetIndex == 0);
        sf2OutBtn_->blockSignals(false);
    }
    if (korgOutBtn_) {
        korgOutBtn_->blockSignals(true);
        korgOutBtn_->setChecked(targetIndex == 1);
        korgOutBtn_->blockSignals(false);
    }
}

void MidiPlayerView::setLibraryManager(core::MidiLibraryManager* manager) {
    libraryManager_ = manager;
    refreshLibraryAndSetlists();
}

void MidiPlayerView::refreshLibraryAndSetlists() {
    if (!libraryManager_) return;

    songsList_->clear();
    if (libraryManager_->songs().empty()) {
        songsList_->addItem("Nenhuma música MIDI carregada");
    } else {
        for (const auto& s : libraryManager_->songs()) {
            auto* item = new QListWidgetItem(QString::fromStdString(s.displayName), songsList_);
            item->setData(Qt::UserRole, QString::fromStdString(s.path));
        }
        songsList_->setCurrentRow(0);
    }

    while (QLayoutItem* child = setlistPillsLayout_->takeAt(0)) {
        if (child->widget()) child->widget()->deleteLater();
        delete child;
    }

    const auto& lists = libraryManager_->setlists();
    if (lists.empty()) {
        currentSetlistIdx_ = -1;
    } else if (currentSetlistIdx_ < 0 || static_cast<std::size_t>(currentSetlistIdx_) >= lists.size()) {
        currentSetlistIdx_ = 0;
    }

    for (std::size_t i = 0; i < lists.size(); ++i) {
        auto* pill = new QPushButton(QString::fromStdString(lists[i].name), setlistPillsContainer_);
        pill->setCheckable(true);
        pill->setChecked(static_cast<int>(i) == currentSetlistIdx_);
        pill->setStyleSheet(
            "QPushButton { background-color: #1c2026; border: 1px solid #3e4552; border-radius: 4px; font-size: 11px; padding: 3px 8px; color: #b0bec5; }"
            "QPushButton:checked { background-color: #1e3a5f; border: 1px solid #4fc3f7; color: #ffffff; font-weight: bold; }");
        connect(pill, &QPushButton::clicked, this, [this, i]() {
            currentSetlistIdx_ = static_cast<int>(i);
            refreshLibraryAndSetlists();
        });
        setlistPillsLayout_->addWidget(pill);
    }

    setlistList_->clear();
    if (currentSetlistIdx_ < 0 || lists[static_cast<std::size_t>(currentSetlistIdx_)].songPaths.empty()) {
        setlistList_->addItem("Setlist vazia");
    } else {
        for (const auto& p : lists[static_cast<std::size_t>(currentSetlistIdx_)].songPaths) {
            auto* item = new QListWidgetItem(QString::fromStdString(libraryManager_->displayNameForPath(p)), setlistList_);
            item->setData(Qt::UserRole, QString::fromStdString(p));
        }
    }
}

QString MidiPlayerView::selectedMidiPath() const {
    auto* activeList = (listTabs_->currentIndex() == 0) ? songsList_ : setlistList_;
    if (auto* item = activeList->currentItem()) {
        return item->data(Qt::UserRole).toString();
    }
    return {};
}

void MidiPlayerView::setPlaybackProgress(double currentSec, double totalSec, int bpm, const QString& lyrics) {
    const int cur = static_cast<int>(currentSec);
    const int tot = static_cast<int>(totalSec);
    timeLabel_->setText(QString("%1:%2 / %3:%4")
        .arg(cur / 60, 2, 10, QChar('0')).arg(cur % 60, 2, 10, QChar('0'))
        .arg(tot / 60, 2, 10, QChar('0')).arg(tot % 60, 2, 10, QChar('0')));
    bpmLabel_->setText(QString("%1 BPM  |  TR: 0").arg(bpm));
    if (!progressSlider_->isSliderDown() && totalSec > 0.0) {
        progressSlider_->blockSignals(true);
        progressSlider_->setValue(static_cast<int>((currentSec / totalSec) * 100.0));
        progressSlider_->blockSignals(false);
    }
    if (!lyrics.isEmpty() && lyricsView_->toPlainText() != lyrics) {
        lyricsView_->setPlainText(lyrics);
    }
}

} // namespace prosound::ui
