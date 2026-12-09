#include "mods/mod_set.h"

#include <algorithm>
#include <cctype>
#include <exception>

#include "core/file.h"
#include "core/log.h"
#include "re/mod_manifest.h"

namespace silver::mods {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        out.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    return out;
}

bool read_text(const std::string& path, std::string& out) {
    try {
        const std::vector<uint8_t> raw = read_file(path);
        out.assign(raw.begin(), raw.end());
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

// Ordnernamen für Mods: ein Pfadteil ohne Punkt am Anfang (".", ".." und versteckte Ordner).
bool plain_folder(const std::string& name) {
    return !name.empty() && name[0] != '.' && name.find_first_of("/\\") == std::string::npos;
}

constexpr int kMaxDepth = 16;

void walk_files(const std::string& dir, const std::string& rel, int depth, std::vector<std::string>& out) {
    if (depth > kMaxDepth) return;
    for (const DirEntry& e : list_directory(dir)) {
        const std::string sub_rel = rel + "/" + e.name;
        if (e.is_directory)
            walk_files(path_join(dir, e.name), sub_rel, depth + 1, out);
        else
            out.push_back(sub_rel);
    }
}

// Pfade (relativ zum Mod-Ordner, mit '/') aller Dateien, die Spieldateien ersetzen können.
std::vector<std::string> overlay_files(const ModInfo& mod) {
    std::vector<std::string> out;
    for (const DirEntry& e : list_directory(mod.dir)) {
        const std::string name = lower(e.name);
        if (e.is_directory && name == "silver")
            walk_files(path_join(mod.dir, e.name), e.name, 0, out);
        else if (!e.is_directory && (name == "fixed.pal" || name == "options.pal"))
            out.push_back(e.name);
    }
    std::sort(out.begin(), out.end());
    return out;
}

void apply_script_status(ModInfo& info) {
    const re::ScriptStatus st = re::script_status(info.script, info.api, kLuaApiVersion);
    if (st == re::ScriptStatus::None) return;
    info.note = re::script_status_text(st, info.api, kLuaApiVersion);
    if (st == re::ScriptStatus::ApiTooNew) {
        info.participates = false;
    } else if (st == re::ScriptStatus::Ok) {
        if (file_exists(path_join(info.dir, info.script))) {
            info.script_ok = true;
            info.note.clear();
        } else {
            info.note = "script file " + info.script + " is missing";
        }
    }
}

}  // namespace

std::string default_mods_dir() {
    return path_join(exe_directory(), "mods");
}

bool valid_folder_name(const std::string& name) {
    return plain_folder(name) && re::is_safe_relative_path(name);
}

std::vector<LoadLine> parse_load_order(const std::string& text) {
    std::vector<LoadLine> out;
    for (const std::string& raw : split_lines(text)) {
        std::string line = trim(raw);
        if (line.empty()) continue;
        bool enabled = true;
        if (line[0] == '#') {
            enabled = false;
            line = trim(line.substr(1));
        }
        if (!valid_folder_name(line)) continue;
        const bool seen =
            std::any_of(out.begin(), out.end(), [&](const LoadLine& l) { return lower(l.folder) == lower(line); });
        if (!seen) out.push_back({line, enabled});
    }
    return out;
}

std::string format_load_order(const std::vector<LoadLine>& lines) {
    std::string text =
        "# re-silver load order, written by the launcher. One mod folder per line, the top line wins.\n"
        "# \"# <folder>\" is a mod that is switched off.\n";
    for (const LoadLine& l : lines) text += (l.enabled ? "" : "# ") + l.folder + "\n";
    return text;
}

ModInfo read_mod_info(const std::string& mods_dir, const std::string& folder) {
    ModInfo info;
    info.folder = folder;
    info.dir = path_join(mods_dir, folder);
    std::string text;
    info.has_ini = read_text(path_join(info.dir, kModIniFile), text);
    const re::ModManifest m = re::ModManifest::parse(text);
    info.name = m.name.empty() ? folder : m.name;
    info.version = m.version;
    info.author = m.author;
    info.description = m.description;
    info.min_engine = m.min_engine;
    info.script = m.script;
    info.api = m.api;
    if (!info.min_engine.empty() && re::compare_versions(info.min_engine, kEngineVersion) > 0) {
        info.participates = false;
        info.note = std::string("needs engine ") + info.min_engine + " (this is " + kEngineVersion + ")";
        return info;
    }
    apply_script_status(info);
    return info;
}

std::shared_ptr<const ModSet> ModSet::load(const std::string& mods_dir, LoadMode mode) {
    if (mode == LoadMode::Original) {
        log_line("Mods: original mode, none loaded");
        return std::make_shared<const ModSet>();
    }
    std::string text;
    if (!read_text(path_join(mods_dir, kLoadOrderFile), text)) return std::make_shared<const ModSet>();
    return build(mods_dir, parse_load_order(text));
}

std::shared_ptr<const ModSet> ModSet::build(const std::string& mods_dir, const std::vector<LoadLine>& lines) {
    auto set = std::make_shared<ModSet>();
    for (const LoadLine& line : lines) {
        if (!line.enabled) continue;
        if (!valid_folder_name(line.folder) || !directory_exists(path_join(mods_dir, line.folder))) {
            set->skipped_.push_back(line.folder + ": folder missing");
            continue;
        }
        ModInfo info = read_mod_info(mods_dir, line.folder);
        info.enabled = true;
        if (!info.participates) {
            set->skipped_.push_back(info.name + ": " + info.note);
            continue;
        }
        set->mods_.push_back(info);
    }
    for (const ModInfo& mod : set->mods_) set->scan(mod);
    return set;
}

void ModSet::scan(const ModInfo& mod) {
    for (const std::string& rel : overlay_files(mod)) {
        const std::string key = overlay_key(rel);
        const auto owner = owners_.find(key);
        if (owner == owners_.end()) {
            overlay_[key] = path_join(mod.dir, rel);
            owners_[key] = mod.name;
        } else if (owner->second != mod.name) {
            conflicts_.push_back({key, owner->second, mod.name});
        }
    }
}

std::string ModSet::describe() const {
    return std::to_string(mods_.size()) + (mods_.size() == 1 ? " mod: " : " mods: ") + std::to_string(overlay_.size()) +
           (overlay_.size() == 1 ? " file, " : " files, ") + std::to_string(conflicts_.size()) +
           (conflicts_.size() == 1 ? " conflict" : " conflicts");
}

void ModSet::log_summary() const {
    if (mods_.empty() && skipped_.empty()) return;
    log_line("Mods: %s", describe().c_str());
    for (size_t i = 0; i < mods_.size(); ++i) {
        const ModInfo& m = mods_[i];
        log_line("  %zu. %s%s%s [%s]%s%s", i + 1, m.name.c_str(), m.version.empty() ? "" : " ", m.version.c_str(),
                 m.folder.c_str(), m.script_ok ? ", Lua" : "", m.note.empty() ? "" : (", " + m.note).c_str());
    }
    for (const ModConflict& c : conflicts_)
        log_line("Mod conflict: %s: \"%s\" wins over \"%s\"", c.file.c_str(), c.winner.c_str(), c.loser.c_str());
    for (const std::string& s : skipped_) log_line("Mod skipped: %s", s.c_str());
}

std::vector<ModInfo> scan_mods(const std::string& mods_dir) {
    std::vector<ModInfo> out;
    if (!directory_exists(mods_dir)) return out;
    const auto listed = [&out](const std::string& folder) {
        return std::any_of(out.begin(), out.end(), [&](const ModInfo& m) { return lower(m.folder) == lower(folder); });
    };
    std::string text;
    if (read_text(path_join(mods_dir, kLoadOrderFile), text)) {
        for (const LoadLine& l : parse_load_order(text)) {
            if (!directory_exists(path_join(mods_dir, l.folder))) continue;  // auch Kommentare, die wie Ordner aussehen
            out.push_back(read_mod_info(mods_dir, l.folder));
            out.back().enabled = l.enabled;
        }
    }
    std::vector<std::string> extra;
    for (const DirEntry& e : list_directory(mods_dir))
        if (e.is_directory && valid_folder_name(e.name) && !listed(e.name)) extra.push_back(e.name);
    std::sort(extra.begin(), extra.end(),
              // NOLINTNEXTLINE(clang-analyzer-cplusplus.Move): kein Verschieben im Vergleich, Fehlalarm der Bibliothek
              [](const std::string& a, const std::string& b) { return lower(a) < lower(b); });
    for (const std::string& name : extra) out.push_back(read_mod_info(mods_dir, name));
    return out;
}

std::vector<LoadLine> to_lines(const std::vector<ModInfo>& mods) {
    std::vector<LoadLine> out(mods.size());
    for (size_t i = 0; i < mods.size(); ++i) out[i] = {mods[i].folder, mods[i].enabled};
    return out;
}

bool save_load_order(const std::string& mods_dir, const std::vector<ModInfo>& mods) {
    if (!make_directory(mods_dir)) return false;
    const std::string text = format_load_order(to_lines(mods));
    try {
        write_file(path_join(mods_dir, kLoadOrderFile), std::vector<uint8_t>(text.begin(), text.end()));
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

size_t move_mod(std::vector<ModInfo>& mods, size_t index, int delta) {
    if (index >= mods.size()) return index;
    const long long to = static_cast<long long>(index) + delta;
    if (to < 0 || to >= static_cast<long long>(mods.size()) || to == static_cast<long long>(index)) return index;
    std::swap(mods[index], mods[size_t(to)]);
    return size_t(to);
}

}  // namespace silver::mods
