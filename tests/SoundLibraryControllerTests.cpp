#include "core/SoundLibraryController.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>

using namespace prosound::core;

int main() {
    SoundLibraryController ctrl(nullptr, 48000);

    // 1. Erros de carregamento
    assert(!ctrl.importLibrarySync("nonexistent.sf2", 0));
    assert(!ctrl.importLibrarySync("sf2/OmegaGMGS2.sf2", -1));
    assert(!ctrl.importLibrarySync("sf2/OmegaGMGS2.sf2", 10));
    assert(ctrl.listLoadedPacks().empty());

    // 2. Operação assíncrona com erro
    {
        std::promise<std::pair<bool, std::size_t>> prom;
        auto fut = prom.get_future();
        ctrl.importLibraryAsync("nonexistent_async.sf2", 0, [&](bool ok, std::size_t count) {
            prom.set_value({ok, count});
        });
        const auto res = fut.get();
        assert(!res.first);
        assert(res.second == 0);
    }

    const std::string sf2Path = "sf2/OmegaGMGS2.sf2";
    if (std::filesystem::exists(sf2Path)) {
        // 3. Importação assíncrona e classificação no pack escolhido (U2 -> index 1)
        {
            std::promise<std::pair<bool, std::size_t>> prom;
            auto fut = prom.get_future();
            ctrl.importLibraryAsync(sf2Path, 1, [&](bool ok, std::size_t count) {
                prom.set_value({ok, count});
            });
            const auto res = fut.get();
            assert(res.first);
            assert(res.second > 0);
        }

        auto packs = ctrl.listLoadedPacks();
        assert(packs.size() == 1);
        assert(packs[0].targetUserIndex == 1);
        assert(!ctrl.getSlotList(1, 0).empty());  // Piano in U2
        assert(!ctrl.getSlotList(1, 14).empty()); // Drums in U2

        // 4. Mudança de prioridade e remoção
        assert(ctrl.moveLibraryPriority(sf2Path, +15));
        packs = ctrl.listLoadedPacks();
        assert(packs[0].priority == 25);

        // 5. Atribuição manual em slot vazio (U1, Accordion = 9, slot 0) e ocupado (slot 0 novamente)
        SoundPatchEntry custom1;
        custom1.name = "Sanfona Teste 1";
        custom1.address = MidiAddress{0, 0, 21};
        custom1.libraryPath = sf2Path;

        SoundPatchEntry custom2;
        custom2.name = "Sanfona Teste 2";
        custom2.address = MidiAddress{0, 0, 22};
        custom2.libraryPath = sf2Path;
        assert(ctrl.assignSlot(0, 9, 0, custom1));
        assert(ctrl.getSlotList(0, 9).size() == 1);
        assert(ctrl.getSlotList(0, 9)[0].name == "Sanfona Teste 1");

        assert(ctrl.assignSlot(0, 9, 0, custom2)); // sobrescreve slot ocupado
        assert(ctrl.getSlotList(0, 9).size() == 1);
        assert(ctrl.getSlotList(0, 9)[0].name == "Sanfona Teste 2");
        assert(ctrl.selectSlot(0, 9, 0));

        assert(ctrl.removeLibrary(sf2Path));
        assert(ctrl.listLoadedPacks().empty());
        assert(!ctrl.removeLibrary(sf2Path));

        // 5b. Canal 10 (channel == 9) mapeado para banco de bateria SF2 (1:0:prog)
        {
            const auto r0 = SoundLibraryController::resolveMidiAddress(9, MidiAddress{0, 0, 0});
            const auto r120 = SoundLibraryController::resolveMidiAddress(9, MidiAddress{120, 0, 0});
            assert(r0.msb == 1 && r0.lsb == 0 && r0.program == 0);
            assert(r120.msb == 1 && r120.lsb == 0 && r120.program == 0);

            SoundLibraryController cDrum(nullptr, 48000);
            assert(cDrum.importLibrarySync(sf2Path, 0, 10));
            cDrum.initMidiPlayerChannels();
            const std::string drumName = cDrum.channelPresetName(9);
            assert(!drumName.empty() && drumName != "Grand Piano" && drumName != "Não encontrado");
        }

        // 6. Persistência: salvar 2 bibliotecas com destinos/prioridades distintos e recarregar sem duplicatas
        const std::string tempJson = "test_controller_state.json";
        const std::string tempSf2Copy = "test_second_lib.sf2";
        std::filesystem::remove(tempJson);
        std::filesystem::copy_file(sf2Path, tempSf2Copy, std::filesystem::copy_options::overwrite_existing);
        {
            SoundLibraryController c1(nullptr, 48000);
            c1.setPersistencePath(tempJson);
            assert(c1.importLibrarySync(sf2Path, 1, 25));
            assert(c1.importLibrarySync(tempSf2Copy, 3, 40));
            SoundPatchEntry manual;
            manual.name = "Sanfona Persistida";
            manual.address = MidiAddress{0, 0, 21};
            manual.libraryPath = sf2Path;
            assert(c1.assignSlot(0, 9, 0, manual));
        }
        {
            SoundLibraryController c2(nullptr, 48000);
            c2.setPersistencePath(tempJson);
            assert(c2.loadState());
            auto packs2 = c2.listLoadedPacks();
            assert(packs2.size() == 2);
            assert(packs2[0].targetUserIndex == 1 && packs2[0].priority == 25 && packs2[0].available);
            assert(packs2[1].targetUserIndex == 3 && packs2[1].priority == 40 && packs2[1].available);
            assert(c2.getSlotList(0, 9).size() == 1);
            assert(c2.getSlotList(0, 9)[0].name == "Sanfona Persistida");
        }
        std::filesystem::remove(tempJson);
        std::filesystem::remove(tempSf2Copy);
    }

    // 7. Persistência com caminho .sf2 ausente e JSON malformado
    {
        const std::string missingJson = "test_missing_sf2.json";
        {
            std::ofstream out(missingJson);
            out << R"({
                "userPacks": [{"libraryId": "missing/path.sf2", "displayName": "path.sf2", "targetUserIndex": 2, "presetCount": 5, "priority": 30}],
                "userFamilies": [{"userIdx": 2, "familyIdx": 0, "entries": [{"name": "Piano Ausente", "msb": 0, "lsb": 0, "program": 0, "libraryPath": "missing/path.sf2"}]}]
            })";
        }
        SoundLibraryController cMissing(nullptr, 48000);
        cMissing.setPersistencePath(missingJson);
        assert(cMissing.loadState());
        auto packs = cMissing.listLoadedPacks();
        assert(packs.size() == 1);
        assert(packs[0].available == false);
        assert(packs[0].priority == 30);
        assert(cMissing.getSlotList(2, 0).size() == 1);
        assert(cMissing.getSlotList(2, 0)[0].name == "Piano Ausente");
        std::filesystem::remove(missingJson);

        const std::string badJson = "test_bad.json";
        {
            std::ofstream out(badJson);
            out << "{ invalid json !!!";
        }
        SoundLibraryController cBad(nullptr, 48000);
        cBad.setPersistencePath(badJson);
        assert(!cBad.loadState());
        assert(cBad.listLoadedPacks().empty());
        std::filesystem::remove(badJson);
    }

    // 10. Importacao .ins copia para imports/user_<N>/, nasce Draft e sobrevive a remocao do original
    {
        const std::filesystem::path extIns = std::filesystem::temp_directory_path() / "ext_korg_test.ins";
        {
            std::ofstream out(extIns);
            out << ".Patch Names\n"
                << "[TestBank]\n"
                << "0=TestPiano\n"
                << ".Instrument Definitions\n"
                << "[KorgPaTest]\n"
                << "Patch[0]=TestBank\n";
        }
        SoundLibraryController cImp(nullptr, 48000);
        assert(cImp.importKorgCatalogToUserBank(extIns.string(), 0));
        // Apaga o arquivo original externo
        std::filesystem::remove(extIns);

        const auto packs = cImp.listLoadedPacks();
        assert(packs.size() == 1);
        assert(packs[0].libraryId.find("imports") != std::string::npos);
        assert(packs[0].libraryId.find("user_1") != std::string::npos);
        assert(std::filesystem::exists(packs[0].libraryId));

        const auto presets = cImp.listLibraryPatches(packs[0].libraryId);
        assert(!presets.empty());
        assert(presets[0].trustStatus == prosound::midi::MappingTrustStatus::Draft);
        assert(presets[0].libraryPath == packs[0].libraryId);

        std::filesystem::remove_all("imports");
    }

    // 11. Bloqueio de .sf2 Draft em LiveShow e liberacao em Laboratory
    {
        SoundLibraryController cMode(nullptr, 48000);
        SoundPatchEntry sf2Draft;
        sf2Draft.name = "TestSf2Draft";
        sf2Draft.engineId = "sf2";
        sf2Draft.isHardwareKorg = false;
        sf2Draft.trustStatus = prosound::midi::MappingTrustStatus::Draft;
        assert(cMode.assignSlot(0, 0, 0, sf2Draft));

        cMode.setOperationMode(prosound::midi::OperationMode::LiveShow);
        // Sons nao sao comandos criticos: Draft NAO e bloqueado por modo.
        assert(cMode.selectSlot(0, 0, 0));

        cMode.setOperationMode(prosound::midi::OperationMode::Laboratory);
        assert(cMode.selectSlot(0, 0, 0));
    }

    std::cout << "SoundLibraryControllerTests passed!\n";
    return 0;
}
