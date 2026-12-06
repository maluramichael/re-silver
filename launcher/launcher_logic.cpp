#include "launcher_logic.h"

#include <cstdio>

namespace silver::launcher {

namespace {

std::wstring quoted(std::wstring s) {
    if (!s.empty() && s.back() == L'\\') s += L'.';
    return L"\"" + s + L"\"";
}

std::wstring number(double v) {
    wchar_t buf[32];
    std::swprintf(buf, 32, L"%g", v);
    return buf;
}

}  // namespace

bool valid_room(const std::wstring& room) {
    int slashes = 0;
    if (room.empty()) return false;
    for (wchar_t c : room) {
        if (c == L'/') {
            ++slashes;
            continue;
        }
        const bool ok = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_';
        if (!ok) return false;
    }
    return slashes == 1 && room.front() != L'/' && room.back() != L'/';
}

std::wstring build_command_line(const Prefs& p) {
    std::wstring a;
    const bool game = valid_room(p.room);
    a += game ? L"-game " + p.room : L"-shell";
    if (!p.game_dir.empty()) a += L" -data " + quoted(p.game_dir);
    if (!game) {
        if (p.play_intro) a += L" -playintro";
        else if (p.skip_intro) a += L" -skipintro";
        if (p.combat_bot) a += L" -combat-bot";
    }
    if (p.mute) a += L" -mute";
    if (p.background) a += L" -background";
    if (!p.shot.empty()) {
        a += L" -shot " + quoted(p.shot);
        if (p.shot_at > 0) a += L" -shot-at " + number(p.shot_at);
    }
    if (p.quit_after > 0) a += L" -quit " + number(p.quit_after);
    if (!p.extra.empty()) a += L" " + p.extra;
    return a;
}

}  // namespace silver::launcher
