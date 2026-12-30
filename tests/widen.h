#pragma once
// UTF-8 to UTF-16 for the calls of setup/game_check.h.
#include <string>

#include "re/launcher/canvas.h"  // next_utf8

namespace silver::test {

inline std::wstring widen(const std::string& utf8) {
    std::wstring out;
    for (size_t at = 0; at < utf8.size();) out += static_cast<wchar_t>(re::launcher::ui::next_utf8(utf8, &at));
    return out;
}

}  // namespace silver::test
