#include "assets/game_data.h"

#include <windows.h>

#include <algorithm>
#include <cctype>

#include "core/file.h"

namespace silver {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void walk(const std::string& dir, const std::string& ext, std::vector<std::string>& out) {
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(path_join(dir, "*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        std::string name = fd.cFileName;
        if (name == "." || name == "..") continue;
        std::string full = path_join(dir, name);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            walk(full, ext, out);
        } else {
            size_t dot = name.find_last_of('.');
            if (dot != std::string::npos && lower(name.substr(dot + 1)) == ext) out.push_back(full);
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

}  // namespace

GameData::GameData(std::string root) : root_(std::move(root)) {}

std::string GameData::path(const std::string& rel) const {
    return path_join(path_join(root_, "silver"), rel);
}

std::string GameData::room_pak(const std::string& room) const {
    size_t slash = room.find_last_of("/\\");
    std::string name = slash == std::string::npos ? room : room.substr(slash + 1);
    const std::string main = path("levels/" + room + "/" + name + ".pak");
    if (file_exists(main)) return main;
    // Ordner ohne <raum>.pak (rain/scaledn1 hat nur rep1.pak): erstes PAK des Ordners nach Namen.
    const std::vector<std::string> all = room_paks(room);
    return all.empty() ? main : all.front();
}

std::string GameData::room_variant_pak(const std::string& room, int variant) const {
    if (variant > 0) {
        const std::string rep = path("levels/" + room + "/rep" + std::to_string(variant) + ".pak");
        if (file_exists(rep)) return rep;
    }
    return room_pak(room);
}

std::vector<std::string> GameData::room_paks(const std::string& room) const {
    std::vector<std::string> out;
    const std::string dir = path("levels/" + room);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(path_join(dir, "*.pak").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) out.push_back(path_join(dir, fd.cFileName));
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end());
    return out;
}

std::string GameData::fixed_palette() const {
    return path_join(root_, "fixed.pal");
}

std::vector<std::string> GameData::find(const std::string& extension) const {
    std::vector<std::string> out;
    walk(path_join(root_, "silver"), lower(extension), out);
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> list_rooms(const GameData& data) {
    std::vector<std::string> rooms;
    const std::string base = lower(data.path("levels/"));
    for (const std::string& p : data.find("pak")) {
        std::string rel = lower(p).substr(base.size());
        for (char& c : rel)
            if (c == '\\') c = '/';
        // gebiet/raum/raum.pak → gebiet/raum; mehrere PAK je Ordner (rep1.pak, rep2.pak) ergeben einen Raum.
        size_t last = rel.find_last_of('/');
        if (last != std::string::npos) rooms.push_back(rel.substr(0, last));
    }
    std::sort(rooms.begin(), rooms.end());
    rooms.erase(std::unique(rooms.begin(), rooms.end()), rooms.end());
    return rooms;
}

}  // namespace silver
