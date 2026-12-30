#include "script/game_vars.h"

#include <cstdio>
#include <string>

// Namen nach silver-reversing-sct sct/game/gamevar.c und docs/catalog/gamevars.md (nur gelesen). Zuordnung zu den
// Nummern in den Dateien: docs/module-vm.md.

namespace silver {
namespace {

// Index = b (dritter Versatz in gamevar.c), Katalognummer = b + 1.
const char* const kGlobalNames[GameVars::kGlobalCount] = {
    "CURRENT_LEVEL",
    "CURRENT_SCENE",
    "CURSOR_X",
    "CURSOR_Y",
    "MOUSE_X",
    "MOUSE_Y",
    "GLOBAL_ABILITY",
    "RENDER_CHARS",
    "RENDER_SPEED",
    "RENDER_FORCE",
    "RENDER_PATH",
    "RENDER_CLICKFACE",
    "ENEMY_FOLLOW_TARGETS",
    "LEFT_HANDED_MOUSE",
    "SOUND_EVENT_LIST",
    "general_movement_anims_table_p",
    "override_attack_anims_table",
    "override_movement_anims_table",
    "global_inventory_p",
    "COMMAND_COMPLETION",
    "PRE_CACHE",
    "alpha_map_data",
    "SMACKER_X",
    "SMACKER_Y",
    "global_selected_weapon",
    "global_behavior",
    "level_scene_names_pp",
    "STATE_OVERRIDE",
    "texture_line_data",
    "scene_counter",
    "INPUT_CONTROL_SYSTEM",
    "CLICKED_DOOR",
    "clicked_character",
    "handle_names_p",
    "item_table",
    "number_of_items_in_item_table",
    "horn_blow_enemy_min",
    "script_object",
    "tricode_names_pp",
    "global_zone_type",
    "room_monster_percent",
    "door_key_table_p",
    "door_restriction_p",
    "global_selected_shield",
    "DISABLE_AI",
    "RENDER_SENSE",
    "compile_init_character",
    "scroll_x_shake",
    "no_inventory",
    "universal_inventory_p",
    "ammo_list_p",
    "play_sting",
    "play_battle_music",
    "pnc_look_use_mask",
    "time",
    "disable_scroll",
    "area_fire_fx_scripts",
    "area_lightning_fx_scripts",
    "area_earth_fx_scripts",
    "area_acid_fx_scripts",
    "area_ice_fx_scripts",
    "area_light_fx_scripts",
    "extra_templates",
    "magic_upgrade_data",
    "char_gen_fx_scripts",
    "max_general_char_sound_events",
    "override_sound_event_list",
    "global_collision_type",
    "control_char_p",
    "attack_anims_table_pp",
    "character_templates_pp",
    "misc_fx_scripts",
    "damage_table_pp",
    "gib_override_table_pp",
    "global_exit_door",
    "map_locations_p",
    "collected_map_p",
    "open_all_doors",
    "char_override_names_pp",
    "items_bought",
    "potion_upgrade_data",
    "saved_games_count",
    "scroll_y_shake",
    "chronicler_variation",
    "MovieActive",
    "current_menu_level_p",
    "gPlayOutro",
    "valid_hero_list_p",
    "zone_under_mouse_type",
    "outro_active",
    "magic_orb_experience_p",
    "script_time",
    "accel_window_width",
    "no_user_input",
    "collected_arrows_p",
    "collected_fire_arrows_p",
    "left_handed",
    "use_mouse_override_sprite",
    "items_in_drag_box",
    "master",
    "changed_scene_via_map",
    nullptr,  // b = 101: unbenannt
};

struct FieldName {
    uint32_t a, b;
    const char* name;
};

// Benannte Felder der Art 4 nach gamevar.c.
const FieldName kFieldNames[] = {
    {3, 4, "LEVEL"},      {3, 8, "STRENGTH"},         {3, 12, "DEXTERITY"},
    {3, 16, "RANGED"},    {3, 20, "WISDOM"},          {3, 24, "CONSTITUTION"},
    {3, 28, "HP"},        {3, 32, "MAGIC"},           {3, 44, "ARMOUR_CLASS"},
    {9, 8, "room_state"}, {9, 44, "is_room_cleared"},
};

}  // namespace

int32_t GameVars::object_field(int32_t object, uint32_t ptr, uint32_t offset) const {
    auto it = objects_.find(std::make_tuple(object, ptr, offset));
    return it == objects_.end() ? 0 : it->second;
}

void GameVars::set_object_field(int32_t object, uint32_t ptr, uint32_t offset, int32_t v) {
    objects_[std::make_tuple(object, ptr, offset)] = v;
}

int32_t GameVars::scene_field(const std::string& room, uint32_t offset) const {
    auto it = scenes_.find(std::make_pair(room, offset));
    return it == scenes_.end() ? 0 : it->second;
}

void GameVars::set_scene_field(const std::string& room, uint32_t offset, int32_t v) {
    scenes_[std::make_pair(room, offset)] = v;
}

int32_t GameVars::level_field(const std::string& level, uint32_t offset) const {
    auto it = levels_.find(std::make_pair(level, offset));
    return it == levels_.end() ? 0 : it->second;
}

void GameVars::set_level_field(const std::string& level, uint32_t offset, int32_t v) {
    levels_[std::make_pair(level, offset)] = v;
}

bool GameVars::get(uint32_t kind, uint32_t a, uint32_t b, const std::string& room, const std::string& level,
                   int32_t& out) const {
    out = 0;
    if (kind == 2) {
        if (a != 0 || b >= kGlobalCount) return false;
        out = globals_[b];
        return true;
    }
    if (kind != 4) return false;
    if (a == kSceneInfo)
        out = scene_field(room, b);
    else if (a == kLevelInfo)
        out = level_field(level, b);
    else
        out = object_field(a == kCreatePreset ? 0 : globals_[kScriptObject], a, b);
    return true;
}

bool GameVars::set(uint32_t kind, uint32_t a, uint32_t b, const std::string& room, const std::string& level,
                   int32_t v) {
    if (kind == 2) {
        if (a != 0 || b >= kGlobalCount) return false;
        globals_[b] = v;
        return true;
    }
    if (kind != 4) return false;
    if (a == kSceneInfo)
        set_scene_field(room, b, v);
    else if (a == kLevelInfo)
        set_level_field(level, b, v);
    else
        set_object_field(a == kCreatePreset ? 0 : globals_[kScriptObject], a, b, v);
    return true;
}

void GameVars::clear() {
    for (int32_t& g : globals_) g = 0;
    objects_.clear();
    scenes_.clear();
    levels_.clear();
}

const char* global_var_name(uint32_t b) {
    return b < GameVars::kGlobalCount ? kGlobalNames[b] : nullptr;
}

uint32_t global_index(const char* name) {
    for (uint32_t b = 0; b < GameVars::kGlobalCount; ++b) {
        const char* n = global_var_name(b);
        if (n && std::string(n) == name) return b;
    }
    return GameVars::kGlobalCount;
}

const char* object_pointer_name(uint32_t a) {
    switch (a) {
        case 1:
            return "chr_body_p";
        case 3:
            return "character_stats_p";
        case 4:
            return "character_combat_p";
        case 5:
            return "character_movement_p";
        case 6:
            return "character_misc_p";
        case 7:
            return "object_p";
        case 8:
            return "level_info_p";
        case 9:
            return "scene_info_p";
        case 10:
            return "character_ai_data_p";
        case 11:
            return "smack_object_p";
        case 12:
            return "psys_p";
        case 0x65:
            return "allocated_slot_adjustment";
        default:
            return nullptr;
    }
}

std::string game_var_label(uint32_t kind, uint32_t a, uint32_t b) {
    if (kind == 2 && a == 0 && b < GameVars::kGlobalCount && kGlobalNames[b]) return kGlobalNames[b];
    if (kind == 4) {
        for (const FieldName& f : kFieldNames)
            if (f.a == a && f.b == b) return f.name;
        if (const char* p = object_pointer_name(a)) return std::string("*") + p + "+" + std::to_string(b / 4);
    }
    char buf[40];
    std::snprintf(buf, sizeof(buf), "unknown_%02x_%02x_%02x", kind, a, b);
    return buf;
}

}  // namespace silver
