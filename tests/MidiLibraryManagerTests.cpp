#include "core/MidiLibraryManager.hpp"

#include <cassert>
#include <filesystem>
#include <iostream>

using namespace prosound::core;

int main() {
    const std::string tempJson = "test_midi_library.json";
    std::filesystem::remove(tempJson);

    {
        MidiLibraryManager mgr;
        mgr.setPersistencePath(tempJson);

        assert(mgr.addSongToLibrary("C:/midis/musica1.mid"));
        assert(!mgr.addSongToLibrary("C:/midis/musica1.mid")); // no duplicate in library
        assert(mgr.addSongToLibrary("C:/midis/musica2.mid"));
        assert(mgr.songs().size() == 2);

        const int s1 = mgr.createSetlist("Show Sexta");
        const int s2 = mgr.createSetlist("Casamento");
        assert(s1 == 0 && s2 == 1);

        assert(mgr.addSongToSetlist(s1, "C:/midis/musica1.mid"));
        assert(!mgr.addSongToSetlist(s1, "C:/midis/musica1.mid")); // duplicate blocked in same setlist
        assert(mgr.addSongToSetlist(s1, "C:/midis/musica2.mid"));
        assert(mgr.addSongToSetlist(s2, "C:/midis/musica1.mid")); // allowed in different setlist

        assert(mgr.moveSongInSetlist(s1, 0, 1));
        assert(mgr.setlists()[0].songPaths[0] == "C:/midis/musica2.mid");
        assert(mgr.setlists()[0].songPaths[1] == "C:/midis/musica1.mid");

        assert(mgr.removeSongFromSetlist(s1, 0));
        assert(mgr.setlists()[0].songPaths.size() == 1);
        assert(mgr.songs().size() == 2); // still in shared library
    }

    // Reload in a new manager
    {
        MidiLibraryManager mgr2;
        mgr2.setPersistencePath(tempJson);
        assert(mgr2.loadState());
        assert(mgr2.songs().size() == 2);
        assert(mgr2.setlists().size() == 2);
        assert(mgr2.setlists()[0].name == "Show Sexta");
        assert(mgr2.setlists()[0].songPaths.size() == 1);
        assert(mgr2.setlists()[1].name == "Casamento");
        assert(mgr2.setlists()[1].songPaths.size() == 1);
    }

    std::filesystem::remove(tempJson);
    std::cout << "MidiLibraryManagerTests passed!\n";
    return 0;
}
