#include "core/SoundCatalog.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace prosound::core;

int main() {
    SoundCatalog catalog;

    // Explicit MSB/LSB mapping per bank (not assuming Bank 1 == MSB 0, LSB 0)
    catalog.setBankAddress(0, 121, 0, "GM2 Bank");
    assert(catalog.bank(0).msb == 121);
    assert(catalog.bank(0).lsb == 0);
    assert(catalog.bank(0).bankName == "GM2 Bank");

    SoundPatchEntry piano;
    piano.address = MidiAddress{121, 0, 0};
    piano.name = "Grand Piano";
    piano.engineId = "sf2";
    piano.libraryPath = "GrandPiano.sf2";

    assert(catalog.assignPatch(0, 0, piano));
    auto found = catalog.findByMidiAddress(MidiAddress{121, 0, 0});
    assert(found.has_value());
    assert(found->name == "Grand Piano");

    // Move patch to Bank 2, Slot 5
    assert(catalog.movePatch(0, 0, 1, 4));
    assert(!catalog.getSlot(0, 0).has_value());
    auto moved = catalog.getSlot(1, 4);
    assert(moved.has_value());
    assert(moved->name == "Grand Piano");

    // Empty initialization: unassigned visual slots must be nullopt
    SoundCatalog emptyCat;
    assert(!emptyCat.getVisualSlot(0, 0, 0).has_value());
    assert(!emptyCat.getVisualSlot(7, 0, 0).has_value());

    // >16 presets in same family (e.g. Brass = 6) stored without truncation
    for (int i = 0; i < 20; ++i) {
        SoundPatchEntry e{MidiAddress{0, 0, static_cast<std::uint8_t>(56 + (i % 8))}, "Brass " + std::to_string(i), "sf2", "GM.sf2", i, 0};
        assert(emptyCat.addPatchToUserFamily(0, 6, e));
    }
    assert(emptyCat.getUserFamilyPatches(0, 6).size() == 20);

    // Non-GM library goes to User (15) even if Program == 0
    SoundPatchEntry custom{MidiAddress{0, 0, 0}, "Sanfona", "sf2", "Sanfona.sf2", 0, 0};
    assert(SoundCatalog::classifyGmFamily(custom, false) == 15);

    // Korg Pa700/Pa4X JSON catalog loading
    SoundCatalog korgCat;
    const std::filesystem::path factoryJson =
        std::filesystem::exists("assets/catalogs/korg_pa_factory.json")
            ? std::filesystem::path("assets/catalogs/korg_pa_factory.json")
            : std::filesystem::path("../../assets/catalogs/korg_pa_factory.json");
    assert(korgCat.loadHardwareCatalogJson(factoryJson.string()));
    assert(korgCat.hardwarePresets().size() >= 50);
    bool foundPiano = false;
    bool foundDrumKit = false;
    for (const auto& p : korgCat.hardwarePresets()) {
        assert(p.isHardwareKorg);
        if (p.category == "Piano" && p.address.msb == 121) {
            foundPiano = true;
        }
        if (p.address.msb == 120 && p.isDrumKit) {
            foundDrumKit = true;
        }
    }
    assert(foundPiano);
    assert(foundDrumKit);

    // CSV import (Categoria;Nome;MSB;LSB;PC;IsDrum)
    const auto tmpCsv = std::filesystem::temp_directory_path() / "prosound_korg_user_test.csv";
    {
        std::ofstream out(tmpCsv);
        out << "Categoria;Nome;MSB;LSB;PC;IsDrum\n";
        out << "Accordion;Sanfona Nordestina User;121;10;21;0\n";
        out << "Drums;Forro Kit User;120;5;1;1\n";
    }
    const std::size_t imported = korgCat.importHardwareCatalogCsv(tmpCsv.string());
    std::filesystem::remove(tmpCsv);
    assert(imported == 2);
    const auto& allHw = korgCat.hardwarePresets();
    assert(allHw[allHw.size() - 2].name == "Sanfona Nordestina User");
    assert(allHw[allHw.size() - 2].address.lsb == 10);
    assert(!allHw[allHw.size() - 2].isDrumKit);
    assert(allHw[allHw.size() - 1].name == "Forro Kit User");
    assert(allHw[allHw.size() - 1].address.msb == 120);
    assert(allHw[allHw.size() - 1].isDrumKit);

    // Cakewalk .ins import (bank = msb * 128 + lsb -> 121*128 + 2 = 15490, 120*128 + 0 = 15360)
    const auto tmpIns = std::filesystem::temp_directory_path() / "prosound_korg_test.ins";
    {
        std::ofstream out(tmpIns);
        out << ".Patch Names\n";
        out << "[Korg Pa User]\n";
        out << "0=Concert Grand Pa\n";
        out << "21=Sanfona Pa\n";
        out << "[Korg Pa Drums]\n";
        out << "0=Standard Kit Pa\n";
        out << ".Instrument Definitions\n";
        out << "[Korg Pa700]\n";
        out << "Patch[15490]=Korg Pa User\n";
        out << "Patch[15360]=Korg Pa Drums\n";
    }
    SoundCatalog insCat;
    const std::size_t insCount = insCat.importHardwareCatalogIns(tmpIns.string());
    std::filesystem::remove(tmpIns);
    assert(insCount == 3);
    assert(insCat.hardwarePresets()[0].address.msb == 121);
    assert(insCat.hardwarePresets()[0].address.lsb == 2);
    assert(insCat.hardwarePresets()[0].address.program == 0);
    assert(insCat.hardwarePresets()[1].name == "Sanfona Pa");
    assert(insCat.hardwarePresets()[1].address.program == 21);
    assert(insCat.hardwarePresets()[2].address.msb == 120);
    assert(insCat.hardwarePresets()[2].isDrumKit);

    // Optional Korg USER default slots generator
    assert(insCat.generateKorgUserDefaultSlots(4) == 20); // 4x4 + 4 DK

    // Validate full Pa700 CSV and Pa4X INS catalogs
    SoundCatalog pa700Cat;
    const auto pa700Path = std::filesystem::exists("assets/catalogs/korg_pa700_completo.csv")
        ? "assets/catalogs/korg_pa700_completo.csv"
        : "../../assets/catalogs/korg_pa700_completo.csv";
    const std::size_t pa700Count = pa700Cat.importHardwareCatalogCsv(pa700Path);
    assert(pa700Count >= 1700);

    SoundCatalog pa4xCat;
    const auto pa4xPath = std::filesystem::exists("assets/catalogs/korg_pa4x_completo.ins")
        ? "assets/catalogs/korg_pa4x_completo.ins"
        : "../../assets/catalogs/korg_pa4x_completo.ins";
    const std::size_t pa4xCount = pa4xCat.importHardwareCatalogIns(pa4xPath);
    assert(pa4xCount > 1000);

    std::cout << "Pa700 CSV loaded: " << pa700Count << " | Pa4X INS loaded: " << pa4xCount << std::endl;
    std::cout << "All SoundCatalogTests passed!" << std::endl;
    return 0;
}
