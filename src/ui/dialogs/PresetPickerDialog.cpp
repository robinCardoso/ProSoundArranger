#include "ui/dialogs/PresetPickerDialog.hpp"
#include "midi/KorgMidiRouter.hpp"

#include <QButtonGroup>
#include <QComboBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <set>

namespace prosound::ui {

PresetPickerDialog::PresetPickerDialog(core::SoundLibraryController& controller,
                                       const std::vector<core::LoadedPackMeta>& packs,
                                       QWidget* parent,
                                       SourceFilter initialFilter,
                                       const midi::KorgMidiRouter* korgRouter)
    : QDialog(parent)
    , controller_(controller)
    , korgRouter_(korgRouter)
    , packs_(packs)
    , filter_(initialFilter) {
    setObjectName("presetPickerDialog");
    setWindowTitle("Selecionar Timbre (SF2 / Korg Pa700/Pa4X)");
    setMinimumSize(520, 420);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);

    // Top quick filter: Todos | SF2 Interno | Korg Pa700/Pa4X
    auto* filterRow = new QHBoxLayout();
    filterRow->setSpacing(4);
    auto* filterGroup = new QButtonGroup(this);
    filterGroup->setExclusive(true);

    auto makeFilterBtn = [this, filterGroup, filterRow](const QString& text, SourceFilter f) {
        auto* btn = new QPushButton(text, this);
        btn->setCheckable(true);
        btn->setChecked(filter_ == f);
        btn->setObjectName("pickerFilterBtn");
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        filterGroup->addButton(btn);
        filterRow->addWidget(btn);
        connect(btn, &QPushButton::clicked, this, [this, f]() {
            filter_ = f;
            rebuildSourceCombo();
        });
        return btn;
    };

    filterAllBtn_ = makeFilterBtn("Todos", SourceFilter::All);
    filterSf2Btn_ = makeFilterBtn("SF2 Interno", SourceFilter::Sf2Only);
    filterKorgBtn_ = makeFilterBtn("Korg Pa700/Pa4X", SourceFilter::KorgOnly);
    layout->addLayout(filterRow);

    libCombo_ = new QComboBox(this);
    libCombo_->setObjectName("pickerCombo");
    layout->addWidget(libCombo_);

    presetTree_ = new QTreeWidget(this);
    presetTree_->setObjectName("presetPickerTree");
    presetTree_->setColumnCount(3);
    presetTree_->setHeaderLabels({"Timbre", "Fonte / Categoria", "MSB:LSB:PC"});
    presetTree_->setRootIsDecorated(false);
    presetTree_->setAlternatingRowColors(true);
    presetTree_->header()->setStretchLastSection(false);
    presetTree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    presetTree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    presetTree_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    layout->addWidget(presetTree_, 1);

    connect(libCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &PresetPickerDialog::populatePresets);
    connect(presetTree_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem*, int) {
        if (const auto p = selectedPatch()) {
            emit presetPreviewRequested(*p);
        }
    });
    connect(presetTree_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem*, int) {
        if (const auto p = selectedPatch()) {
            emit presetPreviewRequested(*p);
            accept();
        }
    });

    rebuildSourceCombo();

    auto* btnRow = new QHBoxLayout();
    auto* importBtn = new QPushButton("Importar (.ins / .csv)", this);
    importBtn->setObjectName("pickerActionBtn");
    auto* captureBtn = new QPushButton("Capturar do Korg", this);
    captureBtn->setObjectName("pickerCaptureBtn");

    connect(importBtn, &QPushButton::clicked, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(
            this, "Importar Catálogo Korg (.ins / .csv)", QString{}, "Instrumentos (*.ins *.csv)");
        if (path.isEmpty()) return;
        std::size_t count = 0;
        if (path.endsWith(".ins", Qt::CaseInsensitive)) {
            count = controller_.importHardwareCatalogIns(path.toStdString());
        } else {
            count = controller_.importHardwareCatalogCsv(path.toStdString());
        }
        if (count == 0) {
            QMessageBox::warning(this, "Importar", "Nenhum timbre válido encontrado no arquivo.");
            return;
        }
        filter_ = SourceFilter::KorgOnly;
        if (filterKorgBtn_) filterKorgBtn_->setChecked(true);
        rebuildSourceCombo();
    });

    connect(captureBtn, &QPushButton::clicked, this, [this]() {
        if (!korgRouter_) {
            QMessageBox::information(this, "Capturar do Korg", "Roteador Korg não disponível.");
            return;
        }
        const auto rec = korgRouter_->lastReceivedBankAndProgram();
        const QString addrText = QString("MSB %1 : LSB %2 : PC %3").arg(rec.msb).arg(rec.lsb).arg(rec.program);
        bool ok = false;
        const QString name = QInputDialog::getText(
            this, "Capturar do Korg",
            QString("Endereço recebido (%1)\nNome do timbre:").arg(addrText),
            QLineEdit::Normal, QString("Korg User %1").arg(rec.program), &ok);
        if (!ok || name.trimmed().isEmpty()) return;
        const QString cat = QInputDialog::getText(
            this, "Categoria", "Categoria (ex: USER, Accordion, Piano):",
            QLineEdit::Normal, QStringLiteral("USER"), &ok);
        if (!ok) return;

        core::SoundPatchEntry entry;
        entry.name = name.trimmed().toStdString();
        entry.category = cat.trimmed().isEmpty() ? "USER" : cat.trimmed().toStdString();
        entry.engineId = "korg_pa";
        entry.isHardwareKorg = true;
        entry.isDrumKit = (rec.msb == 120);
        entry.address = core::MidiAddress{
            static_cast<std::uint8_t>(rec.msb),
            static_cast<std::uint8_t>(rec.lsb),
            static_cast<std::uint8_t>(rec.program)
        };
        controller_.addHardwarePreset(entry);
        filter_ = SourceFilter::KorgOnly;
        if (filterKorgBtn_) filterKorgBtn_->setChecked(true);
        rebuildSourceCombo();
    });

    btnRow->addWidget(importBtn);
    btnRow->addWidget(captureBtn);
    btnRow->addStretch(1);
    auto* cancelBtn = new QPushButton("Cancelar", this);
    cancelBtn->setObjectName("pickerCancelBtn");
    auto* okBtn = new QPushButton("Atribuir", this);
    okBtn->setObjectName("pickerOkBtn");
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(okBtn, &QPushButton::clicked, this, &QDialog::accept);
    btnRow->addWidget(cancelBtn);
    btnRow->addWidget(okBtn);
    layout->addLayout(btnRow);
}

void PresetPickerDialog::rebuildSourceCombo() {
    libCombo_->blockSignals(true);
    libCombo_->clear();

    if (filter_ == SourceFilter::All || filter_ == SourceFilter::KorgOnly) {
        const auto hwPresets = controller_.listHardwarePresets();
        if (!hwPresets.empty()) {
            libCombo_->addItem("Korg Pa700/Pa4X (Todos)", QStringLiteral("__KORG_ALL__"));
            std::set<std::string> seenCats;
            for (const auto& p : hwPresets) {
                if (!p.category.empty() && seenCats.insert(p.category).second) {
                    const QString cat = QString::fromStdString(p.category);
                    libCombo_->addItem(QString("Korg: %1").arg(cat), QStringLiteral("__KORG_CAT__:") + cat);
                }
            }
        }
    }

    if (filter_ == SourceFilter::All || filter_ == SourceFilter::Sf2Only) {
        for (const auto& meta : packs_) {
            libCombo_->addItem(QString("SF2: %1").arg(QString::fromStdString(meta.displayName)),
                               QString::fromStdString(meta.libraryId));
        }
    }

    libCombo_->blockSignals(false);
    populatePresets(libCombo_->count() > 0 ? 0 : -1);
}

void PresetPickerDialog::populatePresets(int comboIndex) {
    presetTree_->clear();
    currentPatches_.clear();
    if (comboIndex < 0) return;

    const QString key = libCombo_->itemData(comboIndex).toString();
    if (key == QLatin1String("__KORG_ALL__")) {
        currentPatches_ = controller_.listHardwarePresets();
    } else if (key.startsWith(QLatin1String("__KORG_CAT__:"))) {
        const std::string cat = key.mid(13).toStdString();
        for (const auto& p : controller_.listHardwarePresets()) {
            if (p.category == cat) {
                currentPatches_.push_back(p);
            }
        }
    } else {
        currentPatches_ = controller_.listLibraryPatches(key.toStdString());
    }

    for (const auto& p : currentPatches_) {
        const QString sourceText = p.isHardwareKorg
            ? QString("Korg · %1").arg(QString::fromStdString(p.category))
            : QStringLiteral("SF2 Interno");
        const QString addrBadge = p.isHardwareKorg
            ? QString("KORG %1:%2:%3").arg(p.address.msb).arg(p.address.lsb).arg(p.address.program)
            : QString("%1:%2:%3").arg(p.address.msb).arg(p.address.lsb).arg(p.address.program);

        auto* item = new QTreeWidgetItem(presetTree_);
        item->setText(0, QString::fromStdString(p.name));
        item->setText(1, sourceText);
        item->setText(2, addrBadge);
    }
    if (presetTree_->topLevelItemCount() > 0) {
        presetTree_->setCurrentItem(presetTree_->topLevelItem(0));
    }
}

std::optional<core::SoundPatchEntry> PresetPickerDialog::selectedPatch() const {
    auto* item = presetTree_->currentItem();
    if (!item) return std::nullopt;
    const int row = presetTree_->indexOfTopLevelItem(item);
    if (row >= 0 && static_cast<std::size_t>(row) < currentPatches_.size()) {
        return currentPatches_[static_cast<std::size_t>(row)];
    }
    return std::nullopt;
}

} // namespace prosound::ui
