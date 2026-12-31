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
    const char* old;  // deutscher Name bis 0.12.2, wird weiter gelesen
    const char* label;
    const char* label_en;  // wie im englischen Handbuch S. 14, wo es die Aktion nennt
    int def;
};

constexpr ActionInfo kActions[kKeyActionCount] = {
    {"hero1", "held1", "Held 1 w\xe4hlen", "Select hero 1", '1'},
    {"hero2", "held2", "Held 2 w\xe4hlen", "Select hero 2", '2'},
    {"hero3", "held3", "Held 3 w\xe4hlen", "Select hero 3", '3'},
    {"all_heroes", "alle", "Alle w\xe4hlen", "Select all heroes", 0xde},
    {"next_hero", "naechster_held",
     "N\xe4"
     "chster Held",
     "Next hero", 0x09},
    // Namen aus global.eng (MAGIC1 bis 3, MISSILE1 bis 4, LST_WEAP, LST_MAGI, LST_RANG, MAP), Vorgaben Handbuch S. 14.
    {"magic1", "magie1", "Magie Level 1", "Magic level 1", 0x70},
    {"magic2", "magie2", "Magie Level 2", "Magic level 2", 0x71},
    {"magic3", "magie3", "Magie Level 3", "Magic level 3", 0x72},
    {"missile1", "geschoss1", "Wurfgescho\xdf 1", "Missile 1", 0x74},
    {"missile2", "geschoss2", "Wurfgescho\xdf 2", "Missile 2", 0x75},
    {"missile3", "geschoss3", "Wurfgescho\xdf 3", "Missile 3", 0x76},
    {"missile4", "geschoss4", "Wurfgescho\xdf 4", "Missile 4", 0x77},
    {"last_weapon", "letzte_waffe", "Vorige Waffe", "Last weapon", '7'},
    {"last_spell", "letzter_zauber", "Voriger Zauber", "Last magic", '8'},
    {"last_ranged", "letzte_fernwaffe", "Vorige Fernwaffe", "Last ranged", '9'},
    {"map", "karte", "Karte", "Map", 'M'},
    {"forward", "vorwaerts", "Vorw\xe4rts (modern)", "Forward (modern)", 'W'},
    {"back", "rueckwaerts",
     "R\xfc"
     "ckw\xe4rts (modern)",
     "Back (modern)", 'S'},
    {"left", "links", "Links (modern)", "Left (modern)", 'A'},
    {"right", "rechts", "Rechts (modern)", "Right (modern)", 'D'},
    {"slash", "schlag", "Schlag (modern)", "Slash (modern)", 'J'},
    {"swing_left", "schwung_links", "Schwung links (modern)", "Swing left (modern)", 'U'},
    {"swing_right", "schwung_rechts", "Schwung rechts (modern)", "Swing right (modern)", 'O'},
    {"thrust", "ausfall", "Ausfall (modern)", "Thrust (modern)", 'I'},
    {"backhand", "rueckhand",
     "R\xfc"
     "ckhand (modern)",
     "Backhand (modern)", 'K'},
    {"special", "spezial", "Spezialangriff (modern)", "Special attack (modern)", 'L'},
    {"ranged", "fernkampf", "Fernkampf (modern)", "Ranged attack (modern)", 'F'},
    {"dodge", "ausweichen", "Ausweichen (modern)", "Dodge (modern)", 0x20},
    {"shield", "schild", "Schild (modern)", "Shield (modern)", 'E'},
    {"ring_menu", "kreismenue", "Kreismen\xfc (modern)", "Ring menu (modern)", 'R'},
    {"next_target", "naechstes_ziel",
     "N\xe4"
     "chstes Ziel (modern)",
     "Next target (modern)", 'T'},
    {"cast_target", "fernzauber", "Fernzauber (modern)", "Ranged spell (modern)", 'Q'},
    {"cast_area", "flaechenzauber",
     "Fl\xe4"
     "chenzauber (modern)",
     "Area spell (modern)", 'G'},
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

std::string action_label(KeyAction a, ui::Lang lang) {
    const ActionInfo& info = kActions[int(a)];
    return lang == ui::Lang::German ? std::string(info.label) : ui::latin(lang, info.label_en);
}

std::string action_ini_name(KeyAction a) {
    return std::string("key_") + kActions[int(a)].ini;
}

std::string action_old_ini_name(KeyAction a) {
    return std::string("taste_") + kActions[int(a)].old;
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
