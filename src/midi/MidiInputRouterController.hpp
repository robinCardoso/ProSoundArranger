#pragma once

#include <QObject>
#include <QString>
#include <array>
#include <cstdint>

namespace prosound::core {
class ArrangerCore;
class ChordRecognizer;
class KorgMidiStylePlayer;
class SoundLibraryController;
}

namespace prosound::midi {

class KorgMidiRouter;

/// Coordenador de entrada MIDI (NoteOn/NoteOff): aplica Split, alimenta o
/// ChordRecognizer, gerencia Sync Start/Stop e roteia para hardware ou motor interno.
class MidiInputRouterController : public QObject {
    Q_OBJECT

public:
    MidiInputRouterController(core::ArrangerCore& core,
                              core::ChordRecognizer& chordRecognizer,
                              KorgMidiRouter* korgRouter,
                              core::KorgMidiStylePlayer* korgStylePlayer,
                              core::SoundLibraryController* libraryController,
                              QObject* parent = nullptr);

    void setSyncStartArmed(bool armed) noexcept { syncStartArmed_ = armed; }
    bool isSyncStartArmed() const noexcept { return syncStartArmed_; }

    void setSyncStopEnabled(bool enabled) noexcept { syncStopEnabled_ = enabled; }
    bool isSyncStopEnabled() const noexcept { return syncStopEnabled_; }

    void setStyleLoaded(bool loaded) noexcept { styleLoaded_ = loaded; }

    void clearHeldNotes() noexcept;

public slots:
    void handleNoteOn(std::uint8_t ch, std::uint8_t note, std::uint8_t vel);
    void handleNoteOff(std::uint8_t ch, std::uint8_t note);

signals:
    void chordChanged(const QString& chordName);
    void syncStartTriggered();
    void syncStopTriggered();

private:
    core::ArrangerCore& core_;
    core::ChordRecognizer& chordRecognizer_;
    KorgMidiRouter* korgRouter_{nullptr};
    core::KorgMidiStylePlayer* korgStylePlayer_{nullptr};
    core::SoundLibraryController* libraryController_{nullptr};

    std::array<bool, 128> notesHeld_{};
    bool syncStartArmed_{false};
    bool syncStopEnabled_{false};
    bool styleLoaded_{false};
};

} // namespace prosound::midi
