#include "log_head.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/utsname.h>

#include "re/launcher/canvas.h"  // next_utf8
#endif

#include "game_check.h"

namespace silver::setup {
namespace {

std::wstring wide(const std::string& utf8) {
#ifdef _WIN32
    std::wstring out(size_t(MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), nullptr, 0)), L'\0');
    if (!out.empty()) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), &out[0], int(out.size()));
#else
    std::wstring out;
    for (size_t at = 0; at < utf8.size();) out += static_cast<wchar_t>(re::launcher::ui::next_utf8(utf8, &at));
#endif
    return out;
}

// Release names and the required files of game_check.cpp are plain ASCII.
std::string ascii(const std::wstring& text) {
    std::string out;
    for (const wchar_t c : text) out += static_cast<char>(c);
    return out;
}

std::string system_name() {
#ifdef _WIN32
    // GetVersionEx answers 6.2 on every Windows since 8 without a compatibility manifest, RtlGetVersion does not.
    using RtlGetVersion = LONG(WINAPI*)(OSVERSIONINFOW*);
    const auto get = reinterpret_cast<RtlGetVersion>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    OSVERSIONINFOW v = {};
    v.dwOSVersionInfoSize = sizeof(v);
    if (!get || get(&v) != 0) return "Windows";
    return "Windows " + std::to_string(v.dwMajorVersion) + "." + std::to_string(v.dwMinorVersion) + " build " +
           std::to_string(v.dwBuildNumber);
#else
    utsname u = {};
    if (uname(&u) != 0) return "unknown";
    return std::string(u.sysname) + " " + u.release + " " + u.machine;
#endif
}

std::string edition(const GameCheck& c) {
    switch (c.state) {
        case GameState::Known:
            return ascii(c.version);
        case GameState::Unknown:
            return "unknown (silver.exe " + (c.exe_sha256.empty() ? "missing" : c.exe_sha256) + ", global.eng " +
                   c.text_sha256 + ")";
        case GameState::Missing:
            break;
    }
    return "no game data (missing " + ascii(c.missing) + ")";
}

}  // namespace

std::string version_line() {
    return std::string("re-silver ") + SILVER_VERSION;
}

Edition edition_of(const std::string& game_dir) {
    const GameCheck check = check_game_dir(wide(game_dir));
    return {check.state != GameState::Missing, edition(check)};
}

std::vector<std::string> log_head(const Edition& edition) {
    return {version_line(), "System: " + system_name(), "Edition: " + edition.text};
}

std::vector<std::string> log_head(const std::string& game_dir) {
    return log_head(edition_of(game_dir));
}

}  // namespace silver::setup
