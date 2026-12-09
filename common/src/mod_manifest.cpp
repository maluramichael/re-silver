// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
#include "re/mod_manifest.h"

#include <cctype>
#include <map>
#include <vector>

namespace re {
namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool is_version(const std::string& s) {
    if (s.empty() || s.front() == '.' || s.back() == '.') return false;
    char prev = 0;
    for (const char c : s) {
        if (!((c >= '0' && c <= '9') || c == '.') || (c == '.' && prev == '.')) return false;
        prev = c;
    }
    return true;
}

}  // namespace

ModManifest ModManifest::parse(const std::string& ini_text) {
    std::map<std::string, std::string> kv;
    size_t pos = ini_text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    while (pos <= ini_text.size()) {
        size_t end = ini_text.find('\n', pos);
        if (end == std::string::npos) end = ini_text.size();
        const std::string line = trim(ini_text.substr(pos, end - pos));
        pos = end + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = lower(trim(line.substr(0, eq)));
        std::string value = trim(line.substr(eq + 1));
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
        if (!key.empty() && kv.find(key) == kv.end()) kv[key] = value;
    }
    auto get = [&kv](const char* key) {
        const auto it = kv.find(key);
        return it == kv.end() ? std::string() : it->second;
    };
    ModManifest m;
    m.name = get("name");
    m.version = get("version");
    m.author = get("author");
    m.description = get("description");
    m.min_engine = get("min_engine");
    m.script = get("script");
    m.api = get("api");
    return m;
}

int compare_versions(const std::string& a, const std::string& b) {
    auto parts = [](const std::string& s) {
        std::vector<long> out;
        long v = 0;
        bool any = false;
        for (const char c : s) {
            if (c >= '0' && c <= '9') {
                v = v * 10 + (c - '0');
                any = true;
            } else if (c == '.') {
                out.push_back(v);
                v = 0;
                any = false;
            } else {
                break;
            }
        }
        if (any || out.empty()) out.push_back(v);
        return out;
    };
    const std::vector<long> x = parts(a), y = parts(b);
    for (size_t i = 0; i < x.size() || i < y.size(); ++i) {
        const long u = i < x.size() ? x[i] : 0, w = i < y.size() ? y[i] : 0;
        if (u != w) return u < w ? -1 : 1;
    }
    return 0;
}

bool is_safe_relative_path(const std::string& path) {
    if (path.empty() || path.front() == '/' || path.front() == '\\') return false;
    size_t pos = 0;
    while (pos <= path.size()) {
        size_t end = path.find_first_of("/\\", pos);
        if (end == std::string::npos) end = path.size();
        const std::string part = path.substr(pos, end - pos);
        pos = end + 1;
        if (part.empty() || part == "." || part == "..") return false;
        if (part.find_first_of(":*?\"<>|") != std::string::npos) return false;
        for (const char c : part)
            if (static_cast<unsigned char>(c) < 32) return false;
        if (part.back() == '.' || part.back() == ' ') return false;
        // Gerätenamen, mit und ohne Endung ("nul.txt" öffnet unter Windows das Gerät).
        const std::string stem = lower(part.substr(0, part.find('.')));
        if (stem == "con" || stem == "prn" || stem == "aux" || stem == "nul" || stem == "conin$" || stem == "conout$")
            return false;
        if (stem.size() == 4 && (stem.compare(0, 3, "com") == 0 || stem.compare(0, 3, "lpt") == 0) && stem[3] >= '0' &&
            stem[3] <= '9')
            return false;
    }
    return true;
}

ScriptStatus script_status(const std::string& script, const std::string& api, const std::string& host_api) {
    if (script.empty()) return ScriptStatus::None;
    if (!is_safe_relative_path(script)) return ScriptStatus::BadPath;
    if (api.empty()) return ScriptStatus::ApiMissing;
    if (!is_version(api)) return ScriptStatus::ApiInvalid;
    if (compare_versions(api, host_api) > 0) return ScriptStatus::ApiTooNew;
    return ScriptStatus::Ok;
}

std::string script_status_text(ScriptStatus status, const std::string& api, const std::string& host_api) {
    switch (status) {
        case ScriptStatus::None:
        case ScriptStatus::Ok:
            return std::string();
        case ScriptStatus::BadPath:
            return "script is not a path inside the mod folder";
        case ScriptStatus::ApiMissing:
            return "script needs an api version in mod.ini";
        case ScriptStatus::ApiInvalid:
            return "api \"" + api + "\" is not a version number";
        case ScriptStatus::ApiTooNew:
            return "needs Lua API " + api + " (this is " + host_api + ")";
    }
    return std::string();
}

}  // namespace re
