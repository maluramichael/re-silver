#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/vec3.h"
#include "script/null_api.h"

namespace silver::game {

class GameSession;
class SaveAccess;
struct Actor;

// GameApi des Spielkerns: bedient die Skriptfunktionen für Laufen, Figuren, Räume, Ausgänge, Raumzustand, Töne,
// Musik, Raumanimationen und Kamera mit der GameSession. Kampf und Gegenstände gehen an die Platzhalter
// (CombatSink, ItemSink in game/sinks.h), Dialoge an game/dialog_runner.h. Alles andere fällt an NullApi::unhandled
// (zählt und liefert die Standardwerte aus engine/script/null_api.h, auch Zufall und Zeitgeber). Namen und Bedeutung
// der Funktionen nach silver-sct docs/catalog/functions.md und func_refs (nur gelesen, teils geraten); was hier jeweils
// angenommen ist, steht an der Methode und in docs/module-spiel.md.
class GameApiImpl : public NullApi {
public:
    // Kennungsbereiche (frei gewählt, getrennt von NullApi::kHandleBase und ScriptVm::kDataBase).
    static constexpr int32_t kActorBase = 0x00c00000;     // Figuren: Basis + 16 * n
    static constexpr int32_t kAnimBase = 0x00d00000;      // load_anim
    static constexpr int32_t kSoundBase = 0x00e00000;     // play_loaded_sound
    static constexpr int32_t kRoomAnimBase = 0x00f00000;  // play_2d_anim
    static constexpr int32_t kPosBase = 0x0c000000;       // get_char_pos: Lage einer Figur als "Zeiger"

    explicit GameApiImpl(GameSession& s) : s_(s) {}

    // Lage aus einem Skriptargument: Datenadresse mit drei Wörtern x, y, z oder Zeiger aus get_char_pos.
    bool resolve_pos(int32_t ptr, Vec3& out) const;
    const std::vector<std::string>& loaded_anims() const { return anims_; }
    void reset();

    // ---- Figur ----
    int32_t create_waypoint(int32_t x, int32_t y, int32_t z) override;
    int32_t add_waypoint_to_char(int32_t char_ptr, int32_t waypoint) override;
    int32_t is_char_handle_in_level(int32_t char_handle_id) override;
    int32_t reset_local_timer() override;
    int32_t is_local_timer_greater_than(int32_t time) override;
    int32_t is_local_timer_between(int32_t min_time, int32_t max_time) override;
    int32_t char_walk_to(int32_t char_ptr, int32_t x, int32_t y, int32_t z) override;
    int32_t char_walk_to_pos(int32_t char_ptr, int32_t position_ptr) override;
    int32_t set_char_running(int32_t char_ptr) override;
    int32_t set_char_walking(int32_t char_ptr) override;
    int32_t char_approach_char_pos(int32_t src_char_ptr, int32_t dest_char_ptr, int32_t radius) override;
    int32_t is_char_standing(int32_t char_ptr) override;
    int32_t char_turn_to_pos(int32_t char_ptr, int32_t pos_ptr) override;
    int32_t clear_char_waypoints() override;
    int32_t char_stop(int32_t char_ptr) override;
    int32_t get_char_handle_id(int32_t char_ptr) override;
    int32_t get_char_pos(int32_t char_ptr) override;
    int32_t get_char_handle(int32_t char_handle_id) override;
    int32_t get_david_char() override;
    int32_t get_next_char_from_list() override;
    int32_t get_selected_hero() override;
    int32_t get_char_x(int32_t char_ptr) override;
    int32_t get_char_y(int32_t char_ptr) override;
    int32_t get_char_z(int32_t char_ptr) override;
    int32_t create_char(int32_t pos_ptr, int32_t char_string_id, int32_t face, int32_t init_state) override;
    int32_t fn_161(int32_t name_ptr) override;  // create_char_from_preset
    int32_t is_char_at_pos(int32_t char_ptr, int32_t pos_ptr, int32_t radius) override;
    int32_t fn_258(int32_t door) override;  // abgewählte Gefährten ins Lager (game/camp.h)
    int32_t remove_char(int32_t char_ptr) override;
    int32_t load_anim(int32_t anim_name_ptr) override;
    int32_t load_char_anim(int32_t char_ptr, int32_t anim_table) override;
    int32_t fly_to_pos(int32_t char_ptr, int32_t is_run, int32_t pos_ptr) override;
    int32_t chars_face_opposite(int32_t char1_ptr, int32_t char2_ptr) override;
    int32_t char_teleport_to_pos(int32_t char_ptr, int32_t position_ptr, int32_t unknown) override;
    int32_t play_char_anim(int32_t char_ptr, int32_t anim_name_ptr, int32_t unknown) override;
    int32_t char_unfollow_char(int32_t char_ptr) override;
    int32_t char_follow_char(int32_t char1_ptr, int32_t char2_ptr) override;
    int32_t fn_25(int32_t a0, int32_t a1) override;  // zu einer Figur gehen (Kampfrunde, vermutet)

    // ---- Raum ----
    int32_t save_pos_to_room_memory(int32_t id, int32_t x, int32_t y, int32_t z) override;
    int32_t char_exit_door(int32_t char_ptr, int32_t door_number) override;
    int32_t play_2d_anim(int32_t anim_name_ptr, int32_t on_repeat, int32_t a2, int32_t play_flag_ptr) override;
    int32_t load_pos_from_room_memory(int32_t id, int32_t unpack_memory_location) override;
    int32_t fn_278(int32_t zone, int32_t room, int32_t state) override;
    int32_t set_scene_overwrite_act(int32_t zone_name, int32_t room_name, int32_t door) override;

    // ---- Gegenstand (an ItemSink, docs/module-gegenstaende.md) ----
    int32_t add_item_to_char(int32_t char_ptr, int32_t item_type, int32_t is_equiped, int32_t is_dropped) override;
    int32_t create_item(int32_t item_type) override;
    int32_t fn_96(int32_t a0, int32_t a1) override;
    int32_t fn_56(int32_t a0, int32_t a1) override;
    int32_t fn_66(int32_t a0, int32_t a1) override;
    int32_t fn_155(int32_t a0, int32_t a1, int32_t a2) override;
    int32_t char_remove_magic_and_weapons(int32_t char_ptr) override;
    int32_t fn_104(int32_t a0) override;  // store_char_equipment
    int32_t fn_125(int32_t a0) override;  // restore_char_equipment
    int32_t put_item_in_position(int32_t position_ptr, int32_t item_id, int32_t flag1, int32_t flag2) override;
    int32_t get_char_item_if_equiped(int32_t char_ptr, int32_t item_type) override;
    int32_t fn_141(int32_t char_ptr, int32_t handle_kind) override;
    int32_t fn_142() override;
    int32_t fn_207(int32_t predicate, int32_t action, int32_t value, int32_t position_ptr) override;
    int32_t fn_209(int32_t line_ptr) override;
    int32_t set_input_sys_2_if_pos_occupied(int32_t position_ptr, int32_t speed) override;  // 287
    int32_t fn_288(int32_t target_ptr, int32_t speed) override;
    int32_t get_char_movement_ptr(int32_t char_ptr) override;
    int32_t fn_170(int32_t char_ptr) override;
    int32_t fn_175(int32_t a0) override;
    int32_t get_char_item_if_exists(int32_t char_ptr, int32_t item_type) override;
    int32_t remove_item_from_pie(int32_t item_ptr) override;
    int32_t fn_20(int32_t a0, int32_t a1) override;
    int32_t fn_182(int32_t a0, int32_t a1) override;
    int32_t load_item(int32_t item_type) override;
    int32_t fn_202(int32_t a0, int32_t a1, int32_t a2) override;
    int32_t toggle_or_use_char_item(int32_t char_ptr, int32_t item_ptr) override;
    int32_t fn_247(int32_t a0, int32_t a1) override;
    int32_t fn_249(int32_t a0, int32_t a1) override;
    int32_t fn_253(int32_t a0, int32_t a1) override;
    int32_t fn_134() override;
    int32_t run_enemy_generator(int32_t runtime_script_ptr, int32_t time_delay) override;
    int32_t run_wandering_generator(int32_t runtime_script_ptr, int32_t time_delay) override;
    int32_t fn_9(int32_t a0) override;
    int32_t fn_10(int32_t a0) override;
    int32_t fn_290(int32_t a0) override;
    int32_t fn_291(int32_t a0) override;
    int32_t fn_272(int32_t a0) override;

    // Skriptfunktionen ohne eigene Methode: zuerst der Kampf (CombatSink::script_call), sonst NullApi.
    int32_t unhandled(uint32_t function, const int32_t* args, size_t argc) override;

    // ---- Kampf (engine/game/combat.h) ----
    int32_t kill_char(int32_t char_ptr) override;
    int32_t get_num_of_enemies() override;
    int32_t create_enemy_through_door(int32_t enemy_type, int32_t id, int32_t door, int32_t face) override;
    int32_t fn_146(int32_t a0, int32_t a1, int32_t a2, int32_t a3) override;
    int32_t fn_153(int32_t a0, int32_t a1) override;
    int32_t create_enemy(int32_t enemy_type, int32_t id, int32_t position_ptr, int32_t face) override;
    int32_t char_attack(int32_t src_char, int32_t dest_char) override;

    // ---- Laufgruppen (game/group_api.cpp) ----
    int32_t alloc_space_in_general_heap() override;               // 98
    int32_t fn_4(int32_t group, int32_t char_ptr) override;       // group_add_char
    int32_t fn_45(int32_t group) override;                        // is_group_standing
    int32_t fn_46(int32_t group, int32_t door) override;          // group_walk_to_door
    int32_t fn_69(int32_t group) override;                        // group_free
    int32_t fn_99(int32_t group, int32_t position_ptr) override;  // group_walk_to_pos

    // ---- Effekte (game/magic.h; Umsetzung in game/magic_api.cpp) ----
    int32_t fn_30(int32_t a0, int32_t a1) override;
    int32_t set_door_particle_effect(int32_t door_num, int32_t intensity, int32_t type, int32_t time_length) override;
    int32_t play_tele_effect_at_pos(int32_t position_ptr, int32_t num) override;
    int32_t play_3d_fx(int32_t fx_name, int32_t pos_ptr1, int32_t pos_ptr2, int32_t duration) override;
    int32_t apply_effect_on_char(int32_t src_fx_ptr, int32_t set, int32_t num, int32_t char_ptr) override;
    int32_t remove_effect(int32_t effect_ptr) override;

    // ---- Ton ----
    int32_t stop_bgm(int32_t unknown) override;
    int32_t play_loaded_sound(int32_t sound_num, int32_t mode, int32_t sound_set, int32_t pos_ptr) override;
    int32_t load_sound_set(int32_t sound_num) override;
    int32_t play_bgm(int32_t name_ptr) override;
    int32_t set_sound_volume(int32_t sound_ptr, int32_t volume) override;
    int32_t stop_playing_sound(int32_t sound_ptr) override;

    // ---- Kamera ----
    int32_t is_not_force_scrolling() override;
    int32_t force_scroll_to_pos(int32_t pos_ptr) override;

    // ---- Dialog (game/dialog_runner.h, docs/module-dialoge.md) ----
    int32_t start_dialog(int32_t start_dialog, int32_t end_dialog) override;
    int32_t load_next_dialog(int32_t dialog_name_ptr_1, int32_t dialog_name_ptr_2) override;
    int32_t resume_conversation() override;
    int32_t fn_264(int32_t a0) override;
    int32_t fn_265(int32_t a0, int32_t a1) override;
    int32_t fn_268(int32_t a0, int32_t a1) override;
    int32_t load_dialog_by_number(int32_t dialog_name_ptr_1, int32_t dialog_name_ptr_2, int32_t dialog) override;
    int32_t fn_74() override;
    int32_t fn_109() override;
    int32_t fn_210() override;                        // end_dialog
    int32_t fn_138(int32_t line_ptr) override;        // is_party_in_box
    int32_t fn_299(int32_t a0, int32_t a1) override;  // is_char_in_area
    int32_t fn_43(int32_t a0, int32_t a1) override;   // char_walk_to_door
    int32_t fn_139() override;                        // is_path_target_reached
    int32_t fn_219() override;
    int32_t fn_295(int32_t a0) override;
    int32_t open_save_screen(int32_t room_state) override;  // 302, game/story_api.cpp
    int32_t fn_92(int32_t a0) override;
    int32_t fn_101(int32_t a0, int32_t a1) override;
    int32_t fn_171(int32_t a0, int32_t a1) override;

    // ---- Handlung (game/story.h, Umsetzung in game/story_api.cpp; Nummern nach docs/funktionen.tsv) ----
    int32_t fn_230(int32_t zone, int32_t room, int32_t pos_ptr, int32_t state) override;     // change_scene
    int32_t fn_130(int32_t zone, int32_t room) override;                                     // get_room_state
    int32_t fn_280(int32_t zone, int32_t room, int32_t variant) override;                    // set_room_variant
    int32_t fn_193(int32_t char_ptr, int32_t zone, int32_t room, int32_t arrival) override;  // send_char_to_scene
    int32_t fn_113(int32_t zone, int32_t room, int32_t exit, int32_t flags) override;        // set_door_flags_in_scene
    int32_t fn_111() override;                                                               // get_entry_door
    int32_t fn_77(int32_t id, int32_t record, int32_t zone, int32_t room) override;          // save_room_memory_in
    int32_t fn_124(int32_t id, int32_t record, int32_t zone, int32_t room) override;         // load_room_memory_from
    int32_t fn_191(int32_t id, int32_t zone, int32_t room) override;                         // has_room_memory
    int32_t fn_192(int32_t id, int32_t zone, int32_t room) override;                         // has_room_memory_in
    int32_t fn_203(int32_t name) override;                                                   // play_movie
    int32_t fn_204(int32_t name) override;                                                   // play_avi
    int32_t fn_38() override;                                                                // end_game
    int32_t fn_11() override;                                                                // show_map
    int32_t fn_52(int32_t char_ptr) override;
    int32_t create_char_game_history_link(int32_t char_ptr) override;  // 51
    int32_t fn_68() override;                                          // clear_char_history
    int32_t fn_221() override;                                         // restore_char_history
    int32_t fn_248(int32_t item_type, int32_t duration) override;      // show_item_received

    // ---- Sonstiges ----
    int32_t get_input_sys() override;
    int32_t set_input_system(int32_t type) override;
    int32_t log_string(int32_t some_string) override;

private:
    size_t list_pos_ = 0;     // Aufzählung der Gruppe (get_david_char, get_next_char_from_list)
    size_t list_given_ = 0;   // davon gelieferte Gefährten
    friend class SaveAccess;  // game/savegame.cpp
    Actor* actor(int32_t char_ptr) const;
    void pan_to(const Vec3& p, int32_t speed, int32_t follow);                                     // 287, 288
    int32_t spawn_char(std::string id, Vec3 pos, bool has_pos, int32_t face, int32_t init_state);  // 147, 161
    void take_global_inventory(const Actor& a);          // global_inventory_p an eine neue Figur
    void join_if_hero(Actor& a, const std::string& id);  // Vorsilbe h ohne Punkt: in die Gruppe (bis 3)
    void handled(uint32_t function);
    int32_t placeholder(uint32_t function, const int32_t* args, size_t argc);
    bool past_line(int32_t line_ptr, const Vec3& p);                    // 138, 299
    std::vector<Actor*> group_members(int32_t group);                   // game/group_api.cpp
    void group_walk(int32_t group, const Vec3& target);                 // 46, 99
    int32_t item(uint32_t function, const int32_t* args, size_t argc);  // Gegenstände: ItemSink, sonst Platzhalter
    std::string str(int32_t ptr) const;
    std::string room_key(int32_t zone, int32_t room) const;  // "gebiet/raum" in Kleinbuchstaben (game/story_api.cpp)

    GameSession& s_;
    std::vector<std::string> anims_;  // load_anim: Namen, Kennung = kAnimBase + Index
    int32_t next_sound_ = 1;
    int32_t next_room_anim_ = 1;
};

}  // namespace silver::game
