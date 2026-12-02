#include "game/items_data.h"

#include <stdexcept>

#include "assets/game_data.h"
#include "gamedata/data_script.h"
#include "game/animation_set.h"

namespace silver::game {

namespace {

std::string trim(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    return s;
}

}  // namespace

const DoorKey* ItemsData::door_key(const std::string& room, int exit) const {
    for (const DoorKey& k : door_keys)
        if (k.exit == exit && lower_ascii(k.room_name()) == lower_ascii(room)) return &k;
    return nullptr;
}

const AmmoKind* ItemsData::ammo_kind(const std::string& name) const {
    for (const AmmoKind& a : ammo)
        if (a.name == name) return &a;
    return nullptr;
}

ItemsData load_items_data(const GameData& data) {
    ItemsData out;
    try {
        DataScript ds(data, "chars/door_key.sct");
        const int32_t t = ds.global("door_key_table_p");
        if (ds.is_address(t)) {
            for (int i = 0; i < 256; ++i) {
                const int32_t zone = ds.word(t, i * 10);
                if (zone == 0 || !ds.is_address(zone)) break;
                DoorKey k;
                k.zone = lower_ascii(ds.str(zone));
                k.room = lower_ascii(ds.str(ds.word(t, i * 10 + 1)));
                k.exit = ds.word(t, i * 10 + 2);
                k.item = ds.word(t, i * 10 + 3);
                k.pos = {float(ds.word(t, i * 10 + 4)), float(ds.word(t, i * 10 + 5)), float(ds.word(t, i * 10 + 6))};
                k.flag = ds.word(t, i * 10 + 9);
                out.door_keys.push_back(k);
            }
        } else {
            out.warnings.push_back("door_key.sct: door_key_table_p nicht gesetzt");
        }
    } catch (const std::exception& e) {
        out.warnings.push_back(std::string("door_key.sct: ") + e.what());
    }
    try {
        DataScript ds(data, "chars/items/weapons.sct");
        const int32_t t = ds.global("ammo_list_p");
        if (ds.is_address(t)) {
            for (int i = 0; i < 64; ++i) {
                const int32_t name = ds.word(t, i * 2);
                if (name == 0 || !ds.is_address(name)) break;
                const int32_t v = ds.word(t, i * 2 + 1);
                AmmoKind a;
                a.name = trim(ds.str(name));
                if (ds.is_address(v)) {
                    a.max = ds.word(v, 0);
                    a.a = ds.word(v, 1);
                    a.per_pickup = ds.word(v, 2);
                    a.b = ds.word(v, 3);
                }
                out.ammo.push_back(a);
            }
        } else {
            out.warnings.push_back("weapons.sct: ammo_list_p nicht gesetzt");
        }
    } catch (const std::exception& e) {
        out.warnings.push_back(std::string("weapons.sct: ") + e.what());
    }
    return out;
}

}  // namespace silver::game
