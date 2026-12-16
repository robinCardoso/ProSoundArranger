#include "core/SoundCatalog.hpp"

#include <cassert>
#include <iostream>

using namespace prosound::core;

int main() {
    SoundCatalog catalog;

    // 1. Register two libraries with conflicting MSB:LSB:Program (0:0:0)
    catalog.registerLibrary(LibraryInfo{"gm", "OmegaGMGS2.sf2", 10, true});
    catalog.registerLibrary(LibraryInfo{"sanfona", "Sanfona.sf2", 20, true});

    SoundPatchEntry gmPiano{MidiAddress{0, 0, 0}, "GM Piano", "sf2", "OmegaGMGS2.sf2", 0, 10};
    SoundPatchEntry sanfonaLead{MidiAddress{0, 0, 0}, "Sanfona Nordestina", "sf2", "Sanfona.sf2", 0, 20};

    assert(catalog.assignPatch(0, 0, gmPiano));
    assert(catalog.assignPatch(1, 0, sanfonaLead));

    // Higher priority (20) must win regardless of load order
    auto resolved = catalog.resolveByMidiAddress(MidiAddress{0, 0, 0});
    assert(resolved.has_value());
    assert(resolved->name == "Sanfona Nordestina");

    // 2. Changing priority dynamically changes winner
    catalog.setLibraryPriority("gm", 50);
    resolved = catalog.resolveByMidiAddress(MidiAddress{0, 0, 0});
    assert(resolved.has_value());
    assert(resolved->name == "GM Piano");

    // 3. Drum channel resolution (MSB 128 / 120)
    SoundPatchEntry drumKit{MidiAddress{128, 0, 0}, "Standard Kit", "sf2", "OmegaGMGS2.sf2", 128, 50};
    assert(catalog.assignPatch(2, 0, drumKit));
    auto drumResolved = catalog.resolveByMidiAddress(MidiAddress{0, 0, 0}, true);
    assert(drumResolved.has_value());
    assert(drumResolved->name == "Standard Kit");

    // 4. Missing preset returns nullopt
    assert(!catalog.resolveByMidiAddress(MidiAddress{99, 99, 99}).has_value());

    // 5. Removing library removes its slots cleanly
    catalog.removeLibrary("sanfona");
    assert(!catalog.getSlot(1, 0).has_value());
    assert(catalog.libraries().size() == 1);

    std::cout << "All MultiLibraryTests passed!" << std::endl;
    return 0;
}
