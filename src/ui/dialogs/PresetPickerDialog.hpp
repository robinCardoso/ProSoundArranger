#pragma once

#include "core/SoundLibraryController.hpp"

#include <QDialog>
#include <optional>
#include <vector>

namespace prosound::midi { class KorgMidiRouter; }

class QComboBox;
class QPushButton;
class QTreeWidget;

namespace prosound::ui {

class PresetPickerDialog : public QDialog {
    Q_OBJECT

public:
    enum class SourceFilter {
        All = 0,
        Sf2Only = 1,
        KorgOnly = 2
    };

    explicit PresetPickerDialog(core::SoundLibraryController& controller,
                                const std::vector<core::LoadedPackMeta>& packs,
                                QWidget* parent = nullptr,
                                SourceFilter initialFilter = SourceFilter::All,
                                const midi::KorgMidiRouter* korgRouter = nullptr);

    std::optional<core::SoundPatchEntry> selectedPatch() const;

signals:
    void presetPreviewRequested(const core::SoundPatchEntry& patch);

private:
    void rebuildSourceCombo();
    void populatePresets(int comboIndex);

    core::SoundLibraryController& controller_;
    const midi::KorgMidiRouter* korgRouter_{nullptr};
    std::vector<core::LoadedPackMeta> packs_;
    SourceFilter filter_{SourceFilter::All};

    QPushButton* filterAllBtn_{nullptr};
    QPushButton* filterSf2Btn_{nullptr};
    QPushButton* filterKorgBtn_{nullptr};
    QComboBox* libCombo_{nullptr};
    QTreeWidget* presetTree_{nullptr};
    std::vector<core::SoundPatchEntry> currentPatches_;
};

} // namespace prosound::ui
