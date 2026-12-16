#include "core/CatalogPersistence.hpp"

#include <QFile>
#include <cassert>
#include <iostream>

using namespace prosound::core;

int main() {
    const QString testPath = "test_catalog_persistence.json";
    QFile::remove(testPath);

    SoundCatalog original;
    original.registerLibrary(LibraryInfo{"missing_lib", "C:/nonexistent/Missing.sf2", 25, true});
    original.setBankAddress(0, 121, 1, "Custom Bank");
    original.assignPatch(0, 2, SoundPatchEntry{
        MidiAddress{121, 1, 5}, "Bright Piano", "sf2", "C:/nonexistent/Missing.sf2", 5, 25
    });

    assert(CatalogPersistence::saveToFile(original, testPath));

    SoundCatalog restored;
    assert(CatalogPersistence::loadFromFile(restored, testPath));

    // Missing library must be flagged available=false without discarding data
    assert(restored.libraries().size() == 1);
    assert(restored.libraries()[0].id == "missing_lib");
    assert(!restored.libraries()[0].available);
    assert(restored.libraries()[0].priority == 25);

    assert(restored.bank(0).bankName == "Custom Bank");
    assert(restored.bank(0).msb == 121);
    assert(restored.bank(0).lsb == 1);

    auto slot = restored.getSlot(0, 2);
    assert(slot.has_value());
    assert(slot->name == "Bright Piano");
    assert(slot->internalPresetIndex == 5);

    QFile::remove(testPath);
    std::cout << "All CatalogPersistenceTests passed!" << std::endl;
    return 0;
}
