#include "game/key_names.h"

#include <cctype>

namespace silver::game {

namespace {

struct KeyName {
    const char* name;
    int code;
};

// Virtual-Key-Codes wie in winuser.h (die Spielschicht kennt kein Win32).
constexpr KeyName kKeys[] = {
    {"F1", 0x70},     {"F2", 0x71},   {"F3", 0x72},  {"F4", 0x73},    {"F5", 0x74},        {"F6", 0x75},
    {"F7", 0x76},     {"F8", 0x77},   {"F9", 0x78},  {"F10", 0x79},   {"F11", 0x7a},       {"F12", 0x7b},
    {"Insert", 0x2d}, {"Home", 0x24}, {"End", 0x23}, {"Pause", 0x13}, {"Backquote", 0xc0},
};

bool same_name(const char* a, const std::string& b) {
    size_t i = 0;
    for (; a[i] != 0 && i < b.size(); ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    return a[i] == 0 && i == b.size();
}

}  // namespace

const std::vector<int>& menu_key_choices() {
    static std::vector<int> codes;
    if (codes.empty())
        for (const KeyName& k : kKeys) codes.push_back(k.code);
    return codes;
}

std::string key_name(int vk) {
    for (const KeyName& k : kKeys)
        if (k.code == vk) return k.name;
    return std::string();
}

int key_code(const std::string& name) {
    for (const KeyName& k : kKeys)
        if (same_name(k.name, name)) return k.code;
    return -1;
}

}  // namespace silver::game
