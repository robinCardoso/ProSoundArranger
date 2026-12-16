#include "core/MidiLibraryManager.hpp"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

namespace prosound::core {

std::string MidiLibraryManager::extractFileName(const std::string& path) {
    const auto pos = path.find_last_of("/\\");
    return (pos == std::string::npos) ? path : path.substr(pos + 1);
}

void MidiLibraryManager::setPersistencePath(const std::string& jsonPath) {
    persistencePath_ = jsonPath;
}

bool MidiLibraryManager::saveState() const {
    if (persistencePath_.empty()) return false;

    QJsonObject root;
    QJsonArray songsArr;
    for (const auto& s : songs_) {
        QJsonObject obj;
        obj["path"] = QString::fromStdString(s.path);
        obj["displayName"] = QString::fromStdString(s.displayName);
        songsArr.append(obj);
    }
    root["songs"] = songsArr;

    QJsonArray setlistsArr;
    for (const auto& sl : setlists_) {
        QJsonObject obj;
        obj["name"] = QString::fromStdString(sl.name);
        QJsonArray pathsArr;
        for (const auto& p : sl.songPaths) {
            pathsArr.append(QString::fromStdString(p));
        }
        obj["songPaths"] = pathsArr;
        setlistsArr.append(obj);
    }
    root["setlists"] = setlistsArr;

    QSaveFile file(QString::fromStdString(persistencePath_));
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return file.commit();
}

bool MidiLibraryManager::loadState() {
    if (persistencePath_.empty()) return false;

    QFile file(QString::fromStdString(persistencePath_));
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }

    const QJsonObject root = doc.object();
    std::vector<MidiSongEntry> loadedSongs;
    for (const auto& v : root["songs"].toArray()) {
        if (!v.isObject()) continue;
        const QJsonObject obj = v.toObject();
        const std::string path = obj["path"].toString().toStdString();
        if (path.empty()) continue;
        std::string name = obj["displayName"].toString().toStdString();
        if (name.empty()) name = extractFileName(path);
        loadedSongs.push_back(MidiSongEntry{path, name});
    }

    std::vector<MidiSetlist> loadedSetlists;
    for (const auto& v : root["setlists"].toArray()) {
        if (!v.isObject()) continue;
        const QJsonObject obj = v.toObject();
        MidiSetlist sl;
        sl.name = obj["name"].toString().toStdString();
        if (sl.name.empty()) continue;
        for (const auto& pv : obj["songPaths"].toArray()) {
            const std::string p = pv.toString().toStdString();
            if (!p.empty() && std::find(sl.songPaths.begin(), sl.songPaths.end(), p) == sl.songPaths.end()) {
                sl.songPaths.push_back(p);
            }
        }
        loadedSetlists.push_back(std::move(sl));
    }

    songs_ = std::move(loadedSongs);
    setlists_ = std::move(loadedSetlists);
    return true;
}

bool MidiLibraryManager::addSongToLibrary(const std::string& path) {
    if (path.empty()) return false;
    for (const auto& s : songs_) {
        if (s.path == path) return false;
    }
    songs_.push_back(MidiSongEntry{path, extractFileName(path)});
    saveState();
    return true;
}

bool MidiLibraryManager::removeSongFromLibrary(const std::string& path) {
    const auto oldSize = songs_.size();
    songs_.erase(
        std::remove_if(songs_.begin(), songs_.end(),
            [&](const MidiSongEntry& s) { return s.path == path; }),
        songs_.end());
    if (songs_.size() == oldSize) return false;
    saveState();
    return true;
}

int MidiLibraryManager::createSetlist(const std::string& name) {
    if (name.empty()) return -1;
    setlists_.push_back(MidiSetlist{name, {}});
    saveState();
    return static_cast<int>(setlists_.size()) - 1;
}

bool MidiLibraryManager::renameSetlist(int index, const std::string& newName) {
    if (index < 0 || static_cast<std::size_t>(index) >= setlists_.size() || newName.empty()) {
        return false;
    }
    setlists_[static_cast<std::size_t>(index)].name = newName;
    saveState();
    return true;
}

bool MidiLibraryManager::removeSetlist(int index) {
    if (index < 0 || static_cast<std::size_t>(index) >= setlists_.size()) {
        return false;
    }
    setlists_.erase(setlists_.begin() + index);
    saveState();
    return true;
}

bool MidiLibraryManager::addSongToSetlist(int setlistIndex, const std::string& songPath) {
    if (setlistIndex < 0 || static_cast<std::size_t>(setlistIndex) >= setlists_.size() || songPath.empty()) {
        return false;
    }
    auto& paths = setlists_[static_cast<std::size_t>(setlistIndex)].songPaths;
    if (std::find(paths.begin(), paths.end(), songPath) != paths.end()) {
        return false; // Duplicate in this setlist
    }
    paths.push_back(songPath);
    saveState();
    return true;
}

bool MidiLibraryManager::moveSongInSetlist(int setlistIndex, int fromRow, int toRow) {
    if (setlistIndex < 0 || static_cast<std::size_t>(setlistIndex) >= setlists_.size()) {
        return false;
    }
    auto& paths = setlists_[static_cast<std::size_t>(setlistIndex)].songPaths;
    if (fromRow < 0 || toRow < 0 ||
        static_cast<std::size_t>(fromRow) >= paths.size() ||
        static_cast<std::size_t>(toRow) >= paths.size() ||
        fromRow == toRow) {
        return false;
    }
    std::string moved = std::move(paths[static_cast<std::size_t>(fromRow)]);
    paths.erase(paths.begin() + fromRow);
    paths.insert(paths.begin() + toRow, std::move(moved));
    saveState();
    return true;
}

bool MidiLibraryManager::removeSongFromSetlist(int setlistIndex, int row) {
    if (setlistIndex < 0 || static_cast<std::size_t>(setlistIndex) >= setlists_.size()) {
        return false;
    }
    auto& paths = setlists_[static_cast<std::size_t>(setlistIndex)].songPaths;
    if (row < 0 || static_cast<std::size_t>(row) >= paths.size()) {
        return false;
    }
    paths.erase(paths.begin() + row);
    saveState();
    return true;
}

std::string MidiLibraryManager::displayNameForPath(const std::string& path) const {
    for (const auto& s : songs_) {
        if (s.path == path) return s.displayName;
    }
    return extractFileName(path);
}

} // namespace prosound::core
