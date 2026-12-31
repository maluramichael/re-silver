#include "game/key_bindings.h"

#include "game/key_names.h"
#include "re/key_names.h"
#include "re/vk.h"

namespace silver::game {
namespace {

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
    return bindable_key(vk) ? re::key_name(vk) : "";
}

int binding_key_code(const std::string& name) {
    if (name.size() > 1 && name.front() >= '0' && name.front() <= '9') return 0;
    const int vk = re::key_from_name(name);
    return bindable_key(vk) ? vk : 0;
}

bool bindable_key(int vk) {
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z') || (vk >= re::kVkF1 && vk <= re::kVkF12) ||
        (vk >= re::kVkNumpad0 && vk <= re::kVkNumpad9))
        return true;

    switch (vk) {
        case re::kVkSpace:
        case re::kVkTab:
        case re::kVkReturn:
        case re::kVkBack:
        case re::kVkPrior:
        case re::kVkNext:
        case re::kVkEnd:
        case re::kVkHome:
        case re::kVkLeft:
        case re::kVkUp:
        case re::kVkRight:
        case re::kVkDown:
        case re::kVkInsert:
        case re::kVkDelete:
        case re::kVkOem1:
        case re::kVkOem2:
        case re::kVkOem3:
        case re::kVkOem4:
        case re::kVkOem5:
        case re::kVkOem6:
        case re::kVkOem7:
        case re::kVkOemComma:
        case re::kVkOemPeriod:
        case re::kVkOemMinus:
        case re::kVkOemPlus:
            return true;
        default:
            return false;
    }
}

const std::vector<int>& menu_key_choices() {
    static const std::vector<int> codes = {re::kVkF4,     re::kVkF9,   re::kVkF10, re::kVkF11,  re::kVkF12,
                                           re::kVkInsert, re::kVkHome, re::kVkEnd, re::kVkPause};
    return codes;
}

std::string key_name(int vk) {
    for (const int choice : menu_key_choices())
        if (choice == vk) return re::key_name(vk);
    return {};
}

int key_code(const std::string& name) {
    // The menu setting has always accepted names only.
    if (!name.empty() && name.front() >= '0' && name.front() <= '9') return -1;
    const int vk = re::key_from_name(name);
    return key_name(vk).empty() ? -1 : vk;
}

}  // namespace silver::game
