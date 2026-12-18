#include "midi/MidiInputRouterController.hpp"

#include "core/ArrangerCore.hpp"
#include "core/ChordRecognizer.hpp"
#include "core/KorgMidiStylePlayer.hpp"
#include "core/SoundLibraryController.hpp"
#include "midi/KorgMidiRouter.hpp"

namespace prosound::midi {

MidiInputRouterController::MidiInputRouterController(
    core::ArrangerCore& core,
    core::ChordRecognizer& chordRecognizer,
    KorgMidiRouter* korgRouter,
    core::KorgMidiStylePlayer* korgStylePlayer,
    core::SoundLibraryController* libraryController,
    QObject* parent)
    : QObject(parent)
    , core_(core)
    , chordRecognizer_(chordRecognizer)
    , korgRouter_(korgRouter)
    , korgStylePlayer_(korgStylePlayer)
    , libraryController_(libraryController) {
}

void MidiInputRouterController::clearHeldNotes() noexcept {
    notesHeld_.fill(false);
}

void MidiInputRouterController::handleNoteOn(std::uint8_t ch, std::uint8_t note, std::uint8_t vel) {
    notesHeld_[note & 0x7F] = (vel > 0);

    const int splitPt = korgRouter_ ? korgRouter_->splitPoint() : 60;
    if (static_cast<int>(note) < splitPt) {
        chordRecognizer_.noteOn(note, vel);
        const core::ChordResult kch = chordRecognizer_.recognize();
        if (korgStylePlayer_) {
            korgStylePlayer_->setChord(kch.root, kch.quality, kch.bass, kch.valid);
        }
        emit chordChanged(QString::fromStdString(kch.name));
    }

    if (vel > 0 && syncStartArmed_ && styleLoaded_ && korgStylePlayer_ &&
        !korgStylePlayer_->isPlaying()) {
        emit syncStartTriggered();
    }

    if (korgRouter_ && korgRouter_->outputTarget() == OutputTarget::ExternalKorgMidi) {
        korgRouter_->handleIncomingNoteOn(note, vel);
        return;
    }

    if (static_cast<int>(note) < splitPt) {
        core_.handleMidiNoteOn(note, vel);
    }
    if (libraryController_) {
        libraryController_->noteOn(static_cast<int>(ch), note, static_cast<float>(vel) / 127.0f);
    }
}

void MidiInputRouterController::handleNoteOff(std::uint8_t ch, std::uint8_t note) {
    notesHeld_[note & 0x7F] = false;

    if (syncStopEnabled_ && korgStylePlayer_ && korgStylePlayer_->isPlaying()) {
        bool anyHeld = false;
        for (bool held : notesHeld_) {
            if (held) {
                anyHeld = true;
                break;
            }
        }
        if (!anyHeld) {
            emit syncStopTriggered();
        }
    }

    const int splitPt = korgRouter_ ? korgRouter_->splitPoint() : 60;
    if (static_cast<int>(note) < splitPt) {
        chordRecognizer_.noteOff(note);
        const core::ChordResult kch = chordRecognizer_.recognize();
        if (korgStylePlayer_) {
            korgStylePlayer_->setChord(kch.root, kch.quality, kch.bass, kch.valid);
        }
        emit chordChanged(QString::fromStdString(kch.name));
    }

    if (korgRouter_ && korgRouter_->outputTarget() == OutputTarget::ExternalKorgMidi) {
        korgRouter_->handleIncomingNoteOff(note);
        return;
    }

    if (static_cast<int>(note) < splitPt) {
        core_.handleMidiNoteOff(note);
    }
    if (libraryController_) {
        libraryController_->noteOff(static_cast<int>(ch), note);
    }
}

} // namespace prosound::midi
