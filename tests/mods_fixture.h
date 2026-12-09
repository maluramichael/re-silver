#pragma once
// Hilfen für die Mod-Tests (tests/test_mods*.cpp): ein Wegwerf-Ordner neben der Exe, in den Spielordner und
// Mod-Ordner mit kleinen Dateien gelegt werden. Plattformneutral (nur core/file.h), die Fälle laufen auch ohne
// Spieldaten.
#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "core/file.h"

namespace silver::test {

inline void make_dirs(const std::string& path) {
    for (size_t i = 1; i <= path.size(); ++i)
        if (i == path.size() || path[i] == '/' || path[i] == '\\') make_directory(path.substr(0, i));
}

inline void write_text(const std::string& path, const std::string& text) {
    const size_t cut = path.find_last_of("/\\");
    if (cut != std::string::npos) make_dirs(path.substr(0, cut));
    write_file(path, std::vector<uint8_t>(text.begin(), text.end()));
}

inline std::string read_text(const std::string& path) {
    const std::vector<uint8_t> b = read_file(path);
    return std::string(b.begin(), b.end());
}

inline void remove_tree(const std::string& dir) {
    for (const DirEntry& e : list_directory(dir)) {
        const std::string full = path_join(dir, e.name);
        if (e.is_directory)
            remove_tree(full);
        else
            remove_file(full);
    }
    remove_directory(dir);
}

// Ordner <exe>/test_mods_<name>, beim Anlegen und beim Zerstören geleert.
class TempDir {
public:
    explicit TempDir(const std::string& name) : path_(path_join(exe_directory(), "test_mods_" + name)) {
        remove_tree(path_);
        make_dirs(path_);
    }
    ~TempDir() { remove_tree(path_); }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    TempDir(TempDir&&) = delete;
    TempDir& operator=(TempDir&&) = delete;
    const std::string& path() const { return path_; }
    std::string sub(const std::string& rel) const { return path_join(path_, rel); }

private:
    std::string path_;
};

// Legt mods/<folder>/mod.ini (nur wenn ini nicht leer) und die Dateien (relativer Pfad -> Inhalt) an.
inline void write_mod(const std::string& mods_dir, const std::string& folder, const std::string& ini,
                      const std::map<std::string, std::string>& files = {}) {
    const std::string dir = path_join(mods_dir, folder);
    make_dirs(dir);
    if (!ini.empty()) write_text(path_join(dir, "mod.ini"), ini);
    for (const auto& f : files) write_text(path_join(dir, f.first), f.second);
}

// Alle Dateien unter dir mit Größe und Inhalt als ein Text: gleicht der Text vorher und nachher, hat sich nichts
// geändert (Spielordner bleibt unberührt).
inline std::string tree_snapshot(const std::string& dir, const std::string& rel = "") {
    std::vector<std::string> lines;
    for (const DirEntry& e : list_directory(dir)) {
        const std::string full = path_join(dir, e.name), name = rel + "/" + e.name;
        if (e.is_directory) {
            lines.push_back(tree_snapshot(full, name));
        } else {
            lines.push_back(name + "=" + read_text(full));
        }
    }
    std::sort(lines.begin(), lines.end());
    std::string out;
    for (const std::string& l : lines) out += l + "\n";
    return out;
}

}  // namespace silver::test
