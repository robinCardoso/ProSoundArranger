#pragma once

#include <string>
#include <vector>

namespace prosound::core {

struct MidiSongEntry {
    std::string path;
    std::string displayName;
};

struct MidiSetlist {
    std::string name;
    std::vector<std::string> songPaths;
};

/// Manages the shared MIDI song library, multiple named setlists,
/// and JSON persistence without depending on UI widgets.
class MidiLibraryManager {
public:
    void setPersistencePath(const std::string& jsonPath);
    bool saveState() const;
    bool loadState();

    bool addSongToLibrary(const std::string& path);
    bool removeSongFromLibrary(const std::string& path);

    int createSetlist(const std::string& name);
    bool renameSetlist(int index, const std::string& newName);
    bool removeSetlist(int index);

    /// Returns false if songPath is already in the target setlist (no duplicate).
    bool addSongToSetlist(int setlistIndex, const std::string& songPath);
    bool moveSongInSetlist(int setlistIndex, int fromRow, int toRow);
    bool removeSongFromSetlist(int setlistIndex, int row);

    const std::vector<MidiSongEntry>& songs() const noexcept { return songs_; }
    const std::vector<MidiSetlist>& setlists() const noexcept { return setlists_; }
    std::string displayNameForPath(const std::string& path) const;

private:
    static std::string extractFileName(const std::string& path);

    std::string persistencePath_;
    std::vector<MidiSongEntry> songs_;
    std::vector<MidiSetlist> setlists_;
};

} // namespace prosound::core
