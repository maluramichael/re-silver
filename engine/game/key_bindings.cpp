#include "game/key_bindings.h"

#include <cctype>
#include <utility>

namespace silver::game {
namespace {

struct NamedKey {
    int code;
    const char* name;
};

constexpr NamedKey kNamed[] = {
    {0x20, "Space"},    {0x09, "Tab"},  {0x0d, "Enter"},  {0x08, "Backspace"}, {0x21, "PageUp"},
    {0x22, "PageDown"}, {0x23, "End"},  {0x24, "Home"},   {0x25, "Left"},      {0x26, "Up"},
    {0x27, "Right"},    {0x28, "Down"}, {0x2d, "Insert"}, {0x2e, "Delete"},    {0xde, "'"},
    {0xbc, ","},        {0xbe, "."},    {0xbd, "-"},      {0xbb, "+"},         {0xdb, "["},
    {0xdd, "]"},        {0xba, ";"},    {0xbf, "/"},      {0xdc, "\\"},        {0xc0, "`"},
};

// Beschriftungen in Latin-1 (Schrift der Oberfläche, wie die Texte aus global.eng).
struct ActionInfo {
    const char* ini;
    const char* label;
    int def;
};

constexpr ActionInfo kActions[kKeyActionCount] = {
    {"held1", "Held 1 w\xe4hlen", '1'},
    {"held2", "Held 2 w\xe4hlen", '2'},
    {"held3", "Held 3 w\xe4hlen", '3'},
    {"alle", "Alle w\xe4hlen", 0xde},
    {"naechster_held",
     "N\xe4"
     "chster Held",
     0x09},
    // Namen aus global.eng (MAGIC1 bis 3, MISSILE1 bis 4, LST_WEAP, LST_MAGI, LST_RANG, MAP), Vorgaben Handbuch S. 14.
    {"magie1", "Magie Level 1", 0x70},
    {"magie2", "Magie Level 2", 0x71},
    {"magie3", "Magie Level 3", 0x72},
    {"geschoss1", "Wurfgescho\xdf 1", 0x74},
    {"geschoss2", "Wurfgescho\xdf 2", 0x75},
    {"geschoss3", "Wurfgescho\xdf 3", 0x76},
    {"geschoss4", "Wurfgescho\xdf 4", 0x77},
    {"letzte_waffe", "Vorige Waffe", '7'},
    {"letzter_zauber", "Voriger Zauber", '8'},
    {"letzte_fernwaffe", "Vorige Fernwaffe", '9'},
    {"karte", "Karte", 'M'},
    {"vorwaerts", "Vorw\xe4rts (modern)", 'W'},
    {"rueckwaerts",
     "R\xfc"
     "ckw\xe4rts (modern)",
     'S'},
    {"links", "Links (modern)", 'A'},
    {"rechts", "Rechts (modern)", 'D'},
    {"schlag", "Schlag (modern)", 'J'},
    {"schwung_links", "Schwung links (modern)", 'U'},
    {"schwung_rechts", "Schwung rechts (modern)", 'O'},
    {"ausfall", "Ausfall (modern)", 'I'},
    {"rueckhand",
     "R\xfc"
     "ckhand (modern)",
     'K'},
    {"spezial", "Spezialangriff (modern)", 'L'},
    {"fernkampf", "Fernkampf (modern)", 'F'},
    {"ausweichen", "Ausweichen (modern)", 0x20},
    {"schild", "Schild (modern)", 'E'},
};

bool same(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return false;
    return true;
}

}  // namespace

KeyBindings::KeyBindings() {
    for (int i = 0; i < kKeyActionCount; ++i) vk[i] = kActions[i].def;
}

bool KeyBindings::operator==(const KeyBindings& o) const {
    for (int i = 0; i < kKeyActionCount; ++i)
        if (vk[i] != o.vk[i]) return false;
    return true;
}

void KeyBindings::assign(KeyAction a, int key) {
    const int old = vk[int(a)];
    for (int i = 0; i < kKeyActionCount; ++i)
        if (i != int(a) && vk[i] == key) vk[i] = old;
    vk[int(a)] = key;
}

std::string action_label(KeyAction a) {
    return kActions[int(a)].label;
}

std::string action_ini_name(KeyAction a) {
    return std::string("taste_") + kActions[int(a)].ini;
}

std::string binding_key_name(int vk) {
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return std::string(1, char(vk));
    if (vk >= 0x70 && vk <= 0x7b) return "F" + std::to_string(vk - 0x6f);
    if (vk >= 0x60 && vk <= 0x69) return "Num" + std::to_string(vk - 0x60);
    for (const NamedKey& k : kNamed)
        if (k.code == vk) return k.name;
    return std::string();
}

int binding_key_code(const std::string& name) {
    for (int vk = 1; vk < 256; ++vk) {
        const std::string n = binding_key_name(vk);
        if (!n.empty() && same(n, name)) return vk;
    }
    return 0;
}

bool bindable_key(int vk) {
    return vk != 0x1b && !binding_key_name(vk).empty();
}

}  // namespace silver::game
