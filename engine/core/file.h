#pragma once
// The engine's file functions on anvil (re/file.h). Every path is UTF-8.
#include <re/file.h>

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "core/bytes.h"

namespace silver {

using re::executable_dir;
using re::join_path;
using re::make_dirs;
using re::MappedFile;
using re::remove_dir;
using re::remove_file;

// Reading ignores upper and lower case on macOS and Linux (re::native_path); Windows passes the path through.
inline bool file_exists(const std::string& path) {
    return re::file_exists(re::native_path(path));
}
inline bool dir_exists(const std::string& path) {
    return re::dir_exists(re::native_path(path));
}
// Throws std::runtime_error naming the path.
inline std::vector<uint8_t> read_file(const std::string& path) {
    return re::load_file(re::native_path(path));
}

inline void write_file(const std::string& path, const std::vector<uint8_t>& data) {
    if (!re::write_file(path, data)) throw std::runtime_error("cannot write file: " + path);
}

struct DirEntry {
    std::string name;  // without the folder
    bool is_directory = false;
};
// Files, then folders, each sorted without regard to case. Empty if there is no such folder.
inline std::vector<DirEntry> list_directory(const std::string& dir) {
    std::vector<DirEntry> out;
    for (const bool folders : {false, true})
        for (std::string& name : re::list_dir(re::native_path(dir), folders)) out.push_back({std::move(name), folders});
    return out;
}

}  // namespace silver
