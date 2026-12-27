#pragma once
#include <cstddef>
#include <cstdint>

namespace silver {

class ScriptVm;

// Schnittstelle der Engine für die Raumskripte: je Skriptfunktion (0 bis 312) eine virtuelle Methode, gruppiert
// wie in engine/script/functions.cpp. Namen und Parameternamen aus silver-reversing-sct docs/catalog/functions.md
// (nur gelesen, teils geraten), unbenannte heißen fn_<nr>. Die Argumentzahl ist bei allen Aufrufen in den 461
// Dateien gleich (eigener Befund, tests/test_vm.cpp); Funktionen, die nie aufgerufen werden, bekommen die Argumente
// als Feld. Alle Werte sind 32-Bit-Zahlen: Zahlen, Objektkennungen der Engine oder Adressen im Datenabschnitt des
// Raumskripts (auflösen mit vm().read_string(), vm().read_word(), siehe engine/script/vm.h).
//
// Jede Methode ruft ohne Überschreibung unhandled() auf; NullApi (engine/script/null_api.h) protokolliert dort.
// Während eines Aufrufs liefert vm() die laufende VM (Daten, Spielvariablen, request_wait()).
class GameApi {
public:
    virtual ~GameApi() = default;

    // Rückfall für jede nicht überschriebene Funktion und für Aufrufe mit unerwarteter Argumentzahl.
    virtual int32_t unhandled(uint32_t function, const int32_t* args, size_t argc);

    // ---- Figur (115) ----
    virtual int32_t fn_4(int32_t a0, int32_t a1);                                     // 4
    virtual int32_t create_waypoint(int32_t x, int32_t y, int32_t z);                 // 8
    virtual int32_t fn_12(int32_t a0, int32_t a1, int32_t a2, int32_t a3);            // 12
    virtual int32_t set_char_type(int32_t char_ptr, int32_t char_type);               // 15
    virtual int32_t add_waypoint_to_char(int32_t char_ptr, int32_t waypoint);         // 16
    virtual int32_t fn_19(int32_t a0);                                                // 19
    virtual int32_t fn_20(int32_t a0, int32_t a1);                                    // 20
    virtual int32_t is_char_handle_in_level(int32_t char_handle_id);                  // 22
    virtual int32_t char_walk_to(int32_t char_ptr, int32_t x, int32_t y, int32_t z);  // 24
    virtual int32_t char_walk_to_pos(int32_t char_ptr, int32_t position_ptr);         // 26
    virtual int32_t fn_31(int32_t a0, int32_t a1);                                    // 31
    virtual int32_t set_char_running(int32_t char_ptr);                               // 32
    virtual int32_t fn_33(int32_t a0, int32_t a1);                                    // 33
    virtual int32_t set_char_walking(int32_t char_ptr);                               // 34
    virtual int32_t char_approach_char_pos(int32_t src_char_ptr, int32_t dest_char_ptr,
                                           int32_t radius);                  // 35: Katalog sagt 2 Argumente, Dateien 3
    virtual int32_t fn_36(int32_t a0, int32_t a1, int32_t a2);               // 36
    virtual int32_t is_char_standing(int32_t char_ptr);                      // 37
    virtual int32_t fn_39(int32_t a0);                                       // 39
    virtual int32_t fn_40(int32_t a0);                                       // 40
    virtual int32_t fn_42(int32_t a0, int32_t a1);                           // 42
    virtual int32_t fn_43(int32_t a0, int32_t a1);                           // 43
    virtual int32_t fn_47(int32_t a0);                                       // 47
    virtual int32_t fn_50(int32_t a0);                                       // 50
    virtual int32_t create_char_game_history_link(int32_t char_ptr);         // 51
    virtual int32_t char_turn_to_pos(int32_t char_ptr, int32_t pos_ptr);     // 53
    virtual int32_t fn_54(int32_t a0, int32_t a1, int32_t a2, int32_t a3);   // 54
    virtual int32_t fn_55(int32_t a0, int32_t a1);                           // 55
    virtual int32_t fn_59(int32_t a0);                                       // 59
    virtual int32_t fn_62(int32_t a0);                                       // 62
    virtual int32_t clear_char_waypoints();                                  // 63
    virtual int32_t fn_65(int32_t a0, int32_t a1);                           // 65
    virtual int32_t fn_66(int32_t a0, int32_t a1);                           // 66
    virtual int32_t fn_70(int32_t a0, int32_t a1);                           // 70
    virtual int32_t fn_71(int32_t a0, int32_t a1);                           // 71
    virtual int32_t set_char_init_state(int32_t a0, int32_t a1);             // 79: Katalog sagt 1 Argumente, Dateien 2
    virtual int32_t fn_80(int32_t a0, int32_t a1);                           // 80
    virtual int32_t set_char_template(int32_t char_ptr, int32_t char_type);  // 81
    virtual int32_t fn_83(int32_t a0, int32_t a1);                           // 83
    virtual int32_t fn_84(int32_t a0, int32_t a1);                           // 84
    virtual int32_t fn_85(int32_t a0, int32_t a1);                           // 85
    virtual int32_t fn_86(int32_t a0, int32_t a1);                           // 86
    virtual int32_t fn_92(int32_t a0);                                       // 92
    virtual int32_t fn_93(int32_t a0);                                       // 93
    virtual int32_t char_stop(int32_t char_ptr);                             // 95
    virtual int32_t fn_99(int32_t a0, int32_t a1);                           // 99
    virtual int32_t fn_101(int32_t a0, int32_t a1);                          // 101
    virtual int32_t get_char_handle_id(int32_t char_ptr);                    // 102
    virtual int32_t get_char_pos(int32_t char_ptr);                          // 103
    virtual int32_t fn_104(int32_t a0);                                      // 104
    virtual int32_t get_char_handle(int32_t char_handle_id);                 // 105
    virtual int32_t get_char_movement_ptr(int32_t char_ptr);                 // 106
    virtual int32_t fn_108(int32_t a0);                                      // 108
    virtual int32_t get_david_char();                                        // 112
    virtual int32_t get_selected_hero();                                     // 114
    virtual int32_t get_char_x(int32_t char_ptr);                            // 119
    virtual int32_t get_char_y(int32_t char_ptr);                            // 120
    virtual int32_t get_char_z(int32_t char_ptr);                            // 121
    virtual int32_t fn_123(int32_t a0);                                      // 123
    virtual int32_t fn_125(int32_t a0);                                      // 125
    virtual int32_t get_next_char_from_list();                               // 126
    virtual int32_t fn_128(int32_t a0);                                      // 128
    virtual int32_t fn_135(int32_t a0);                                      // 135
    virtual int32_t fn_136(int32_t a0);                                      // 136
    virtual int32_t fn_140(int32_t a0);                                      // 140
    virtual int32_t fn_141(int32_t a0, int32_t a1);                          // 141
    virtual int32_t fn_143(int32_t a0);                                      // 143
    virtual int32_t fn_146(int32_t a0, int32_t a1, int32_t a2, int32_t a3);  // 146
    virtual int32_t create_char(int32_t pos_ptr, int32_t char_string_id,
                                int32_t face_direction_radius_counter_clockwise, int32_t init_state);  // 147
    virtual int32_t fn_148(int32_t a0, int32_t a1, int32_t a2);                                        // 148
    virtual int32_t fn_149(int32_t a0, int32_t a1, int32_t a2);                                        // 149
    virtual int32_t fn_152(int32_t a0, int32_t a1);                                                    // 152
    virtual int32_t fn_155(int32_t a0, int32_t a1, int32_t a2);                                        // 155
    virtual int32_t fn_161(int32_t a0);                                                                // 161
    virtual int32_t fn_163(int32_t a0);                                                                // 163
    virtual int32_t fn_166(int32_t a0);                                                                // 166
    virtual int32_t fn_167(int32_t a0, int32_t a1);                                                    // 167
    virtual int32_t is_char_at_pos(int32_t char_ptr, int32_t pos_ptr, int32_t radius);                 // 168
    virtual int32_t fn_172(int32_t a0);                                                                // 172
    virtual int32_t remove_char(int32_t char_ptr);                                                     // 178
    virtual int32_t fn_179(int32_t a0, int32_t a1);                                                    // 179
    virtual int32_t load_anim(int32_t anim_name_ptr);                                                  // 183
    virtual int32_t load_char_anim(int32_t char_ptr, int32_t anim_table);                              // 187
    virtual int32_t load_char(int32_t char_name_ptr);                                                  // 188
    virtual int32_t fn_194(int32_t a0, int32_t a1);                                                    // 194
    virtual int32_t fn_197(int32_t a0);                                                                // 197
    virtual int32_t fly_to_pos(int32_t char_ptr, int32_t is_run, int32_t pos_ptr);                     // 198
    virtual int32_t fn_214(int32_t a0);                                                                // 214
    virtual int32_t fn_217(int32_t a0);                                                                // 217
    virtual int32_t fn_224(int32_t a0, int32_t a1);                                                    // 224
    virtual int32_t fn_225(int32_t a0, int32_t a1);                                                    // 225
    virtual int32_t fn_226(int32_t a0, int32_t a1, int32_t a2);                                        // 226
    virtual int32_t chars_face_opposite(int32_t char1_ptr, int32_t char2_ptr);                         // 227
    virtual int32_t fn_231(int32_t a0, int32_t a1);                                                    // 231
    virtual int32_t fn_234(int32_t a0);                                                                // 234
    virtual int32_t fn_241(int32_t a0, int32_t a1);                                                    // 241
    virtual int32_t fn_245(int32_t a0);                                                                // 245
    virtual int32_t fn_250(int32_t a0);                                                                // 250
    virtual int32_t fn_252(int32_t a0);                                                                // 252
    virtual int32_t fn_254(int32_t a0);                                                                // 254
    virtual int32_t fn_256(int32_t a0);                                                                // 256
    virtual int32_t fn_257(int32_t a0);                                                                // 257
    virtual int32_t fn_262(int32_t a0, int32_t a1, int32_t a2, int32_t a3);                            // 262
    virtual int32_t fn_265(int32_t a0, int32_t a1);                                                    // 265
    virtual int32_t set_char_lvl(int32_t char_ptr, int32_t lvl);                                       // 266
    virtual int32_t char_teleport_to_pos(int32_t char_ptr, int32_t position_ptr, int32_t unknown);     // 267
    virtual int32_t fn_271(int32_t a0, int32_t a1);                                                    // 271
    virtual int32_t fn_288(int32_t a0, int32_t a1);                                                    // 288
    virtual int32_t fn_294(int32_t a0);                                                                // 294
    virtual int32_t fn_295(int32_t a0);                                                                // 295
    virtual int32_t fn_299(int32_t a0, int32_t a1);                                                    // 299
    virtual int32_t play_char_anim(int32_t char_ptr, int32_t anim_name_ptr, int32_t unknown);          // 300
    virtual int32_t fn_301(int32_t a0);                                                                // 301
    virtual int32_t char_unfollow_char(int32_t char_ptr);                    // 304: Katalog sagt 2 Argumente, Dateien 1
    virtual int32_t char_follow_char(int32_t char1_ptr, int32_t char2_ptr);  // 305
    virtual int32_t fn_306(int32_t a0, int32_t a1);                          // 306

    // ---- Raum (22) ----
    virtual int32_t save_pos_to_room_memory(int32_t id, int32_t x, int32_t y, int32_t z);  // 7
    virtual int32_t remove_face(int32_t pos_ptr);                                          // 14
    virtual int32_t char_exit_door(int32_t char_ptr, int32_t door_number);                 // 44
    virtual int32_t set_door_particle_effect(int32_t door_num, int32_t intensity, int32_t type,
                                             int32_t time_length);                                              // 64
    virtual int32_t fn_77(int32_t a0, int32_t a1, int32_t a2, int32_t a3);                                      // 77
    virtual int32_t fn_113(int32_t a0, int32_t a1, int32_t a2, int32_t a3);                                     // 113
    virtual int32_t fn_124(int32_t a0, int32_t a1, int32_t a2, int32_t a3);                                     // 124
    virtual int32_t fn_130(int32_t a0, int32_t a1);                                                             // 130
    virtual int32_t fn_138(int32_t a0);                                                                         // 138
    virtual int32_t fn_157(int32_t a0, int32_t a1, int32_t a2, int32_t a3);                                     // 157
    virtual int32_t play_2d_anim(int32_t anim_name_ptr, int32_t on_repeat, int32_t a2, int32_t play_flag_ptr);  // 160
    virtual int32_t fn_171(int32_t a0, int32_t a1);                                                             // 171
    virtual int32_t fn_191(int32_t a0, int32_t a1, int32_t a2);                                                 // 191
    virtual int32_t fn_192(int32_t a0, int32_t a1, int32_t a2);                                                 // 192
    virtual int32_t fn_193(int32_t a0, int32_t a1, int32_t a2, int32_t a3);                                     // 193
    virtual int32_t fn_203(int32_t a0);                                                                         // 203
    virtual int32_t fn_209(int32_t a0);                                                                         // 209
    virtual int32_t load_pos_from_room_memory(int32_t id, int32_t unpack_memory_location);                      // 216
    virtual int32_t fn_230(int32_t a0, int32_t a1, int32_t a2, int32_t a3);                                     // 230
    virtual int32_t fn_278(int32_t a0, int32_t a1, int32_t a2);                                                 // 278
    virtual int32_t set_scene_overwrite_act(int32_t zone_name, int32_t room_name, int32_t door);                // 279
    virtual int32_t fn_280(int32_t a0, int32_t a1, int32_t a2);                                                 // 280

    // ---- Gegenstand (14) ----
    virtual int32_t add_item_to_char(int32_t char_ptr, int32_t item_type, int32_t is_equiped, int32_t is_dropped);  // 6
    virtual int32_t create_item(int32_t item_type);                                                             // 48
    virtual int32_t fn_96(int32_t a0, int32_t a1);                                                              // 96
    virtual int32_t char_remove_magic_and_weapons(int32_t char_ptr);                                            // 97
    virtual int32_t put_item_in_position(int32_t position_ptr, int32_t item_id, int32_t flag1, int32_t flag2);  // 154
    virtual int32_t get_char_item_if_equiped(int32_t char_ptr, int32_t item_type);                              // 174
    virtual int32_t get_char_item_if_exists(int32_t char_ptr, int32_t item_type);                               // 176
    virtual int32_t remove_item_from_pie(int32_t item_ptr);                                                     // 181
    virtual int32_t fn_182(int32_t a0, int32_t a1);                                                             // 182
    virtual int32_t load_item(int32_t item_type);                                                               // 184
    virtual int32_t fn_202(int32_t a0, int32_t a1, int32_t a2);                                                 // 202
    virtual int32_t toggle_or_use_char_item(int32_t char_ptr, int32_t item_ptr);                                // 229
    virtual int32_t fn_247(int32_t a0, int32_t a1);                                                             // 247
    virtual int32_t fn_253(int32_t a0, int32_t a1);                                                             // 253

    // ---- Kampf (27) ----
    virtual int32_t fn_1(int32_t a0, int32_t a1);                                                               // 1
    virtual int32_t fn_2(int32_t a0);                                                                           // 2
    virtual int32_t char_play_attack_anim(int32_t char_ptr, int32_t attack, int32_t pos_ptr, int32_t unknown);  // 13
    virtual int32_t fn_23(int32_t a0, int32_t a1);                                                              // 23
    virtual int32_t fn_25(int32_t a0, int32_t a1);                                                              // 25
    virtual int32_t char_shoot_char(int32_t char1_ptr, int32_t char2_ptr);                                      // 28
    virtual int32_t char_shoot_bow(int32_t char_ptr, int32_t position_ptr);                                     // 29
    virtual int32_t fn_30(int32_t a0, int32_t a1);                                                              // 30
    virtual int32_t fn_41(int32_t a0);                                                                          // 41
    virtual int32_t fn_58(int32_t a0);                                                                          // 58
    virtual int32_t fn_60(int32_t a0);                                                                          // 60
    virtual int32_t kill_char(int32_t char_ptr);                                                                // 67
    virtual int32_t freeze_enemy(int32_t char_ptr);                                                             // 72
    virtual int32_t fn_100(int32_t a0, int32_t a1, int32_t a2, int32_t a3);                                     // 100
    virtual int32_t get_num_of_enemies();                                                                       // 129
    virtual int32_t create_enemy_through_door(int32_t enemy_type, int32_t id, int32_t door,
                                              int32_t face_direction_radius_counter_clockwise);  // 150
    virtual int32_t create_enemy(int32_t enemy_type, int32_t id, int32_t position_ptr,
                                 int32_t face_direction_radius_counter_clockwise);                         // 151
    virtual int32_t run_enemy_generator(int32_t runtime_script_ptr, int32_t time_delay);                   // 164
    virtual int32_t run_wandering_generator(int32_t runtime_script_ptr, int32_t time_delay);               // 165
    virtual int32_t char_attack(int32_t src_char, int32_t dest_char);                                      // 199
    virtual int32_t play_tele_effect_at_pos(int32_t position_ptr, int32_t num);                            // 232
    virtual int32_t play_3d_fx(int32_t fx_name, int32_t pos_ptr1, int32_t pos_ptr2, int32_t duration);     // 244
    virtual int32_t apply_effect_on_char(int32_t src_fx_ptr, int32_t set, int32_t num, int32_t char_ptr);  // 246
    virtual int32_t fn_259(int32_t a0);                                                                    // 259
    virtual int32_t fn_260(int32_t a0, int32_t a1, int32_t a2);                                            // 260
    virtual int32_t play_char_ai_script(int32_t char_ptr, int32_t anim_table_ptr);                         // 263
    virtual int32_t remove_effect(int32_t effect_ptr);                                                     // 286

    // ---- Ton (13) ----
    virtual int32_t stop_bgm(int32_t unknown);                                                               // 88
    virtual int32_t fn_89(int32_t a0);                                                                       // 89
    virtual int32_t fn_117(int32_t a0, int32_t a1, int32_t a2, int32_t a3);                                  // 117
    virtual int32_t fn_127(int32_t a0, int32_t a1);                                                          // 127
    virtual int32_t fn_159(int32_t a0, int32_t a1);                                                          // 159
    virtual int32_t play_loaded_sound(int32_t sound_num, int32_t mode, int32_t sound_set, int32_t pos_ptr);  // 162
    virtual int32_t load_sound_set(int32_t sound_num);                                                       // 189
    virtual int32_t play_bgm(int32_t name_ptr);                                                              // 200
    virtual int32_t fn_236(int32_t a0, int32_t a1, int32_t a2, int32_t a3);                                  // 236
    virtual int32_t fn_251(int32_t a0, int32_t a1);                                                          // 251
    virtual int32_t fn_282(int32_t a0, int32_t a1);                                                          // 282
    virtual int32_t set_sound_volume(int32_t sound_ptr, int32_t volume);                                     // 284
    virtual int32_t stop_playing_sound(int32_t sound_ptr);                                                   // 293

    // ---- Kamera (3) ----
    virtual int32_t is_not_force_scrolling();              // 94
    virtual int32_t force_scroll_to_pos(int32_t pos_ptr);  // 255
    virtual int32_t fn_275(int32_t a0, int32_t a1);        // 275

    // ---- Dialog (6) ----
    virtual int32_t start_dialog(int32_t start_dialog, int32_t end_dialog);                                       // 75
    virtual int32_t load_next_dialog(int32_t dialog_name_ptr_1, int32_t dialog_name_ptr_2);                       // 110
    virtual int32_t resume_conversation();                                                                        // 223
    virtual int32_t fn_264(int32_t a0);                                                                           // 264
    virtual int32_t fn_268(int32_t a0, int32_t a1);                                                               // 268
    virtual int32_t load_dialog_by_number(int32_t dialog_name_ptr_1, int32_t dialog_name_ptr_2, int32_t dialog);  // 269

    // ---- Sonstiges (113) ----
    virtual int32_t fn_0(int32_t a0, int32_t a1);              // 0
    virtual int32_t fn_3();                                    // 3
    virtual int32_t fn_5(const int32_t* args, size_t argc);    // 5: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_9(int32_t a0);                          // 9
    virtual int32_t fn_10(int32_t a0);                         // 10
    virtual int32_t fn_11();                                   // 11
    virtual int32_t fn_17(const int32_t* args, size_t argc);   // 17: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_18(int32_t a0);                         // 18
    virtual int32_t fn_21(int32_t a0, int32_t a1);             // 21
    virtual int32_t fn_27(const int32_t* args, size_t argc);   // 27: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_38();                                   // 38
    virtual int32_t fn_45(int32_t a0);                         // 45
    virtual int32_t fn_46(int32_t a0, int32_t a1);             // 46
    virtual int32_t fn_49(const int32_t* args, size_t argc);   // 49: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_52(int32_t a0);                         // 52
    virtual int32_t fn_56(int32_t a0, int32_t a1);             // 56
    virtual int32_t fn_57(const int32_t* args, size_t argc);   // 57: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_61();                                   // 61
    virtual int32_t fn_68();                                   // 68
    virtual int32_t fn_69(int32_t a0);                         // 69
    virtual int32_t fn_73();                                   // 73
    virtual int32_t fn_74();                                   // 74
    virtual int32_t fn_76();                                   // 76
    virtual int32_t fn_78(int32_t a0);                         // 78
    virtual int32_t fn_82(const int32_t* args, size_t argc);   // 82: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_87(const int32_t* args, size_t argc);   // 87: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_90(int32_t a0);                         // 90
    virtual int32_t fn_91(const int32_t* args, size_t argc);   // 91: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t alloc_space_in_general_heap();             // 98
    virtual int32_t fn_107(int32_t a0, int32_t a1);            // 107
    virtual int32_t fn_109();                                  // 109
    virtual int32_t fn_111();                                  // 111
    virtual int32_t fn_115();                                  // 115
    virtual int32_t fn_116();                                  // 116
    virtual int32_t get_input_sys();                           // 118
    virtual int32_t fn_122(const int32_t* args, size_t argc);  // 122: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_131(const int32_t* args, size_t argc);  // 131: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_132(const int32_t* args, size_t argc);  // 132: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_133();                                  // 133
    virtual int32_t fn_134();                                  // 134
    virtual int32_t fn_137(const int32_t* args, size_t argc);  // 137: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_139();                                  // 139
    virtual int32_t fn_142();                                  // 142
    virtual int32_t fn_144();                                  // 144
    virtual int32_t fn_145(const int32_t* args, size_t argc);  // 145: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_153(int32_t a0, int32_t a1);            // 153
    virtual int32_t fn_156(int32_t a0, int32_t a1);            // 156
    virtual int32_t fn_158(int32_t a0);                        // 158
    virtual int32_t fn_169(const int32_t* args, size_t argc);  // 169: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_170(int32_t a0);                        // 170
    virtual int32_t fn_173(const int32_t* args, size_t argc);  // 173: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_175(int32_t a0);                        // 175
    virtual int32_t fn_177();                                  // 177
    virtual int32_t fn_180(int32_t a0);                        // 180
    virtual int32_t fn_185(int32_t a0);                        // 185
    virtual int32_t fn_186(const int32_t* args, size_t argc);  // 186: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_190(const int32_t* args, size_t argc);  // 190: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_195();                                  // 195
    virtual int32_t fn_196(const int32_t* args, size_t argc);  // 196: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_201();                                  // 201
    virtual int32_t fn_204(int32_t a0);                        // 204
    virtual int32_t log_string(int32_t some_string);           // 205
    virtual int32_t log_var(int32_t some_var);                 // 206
    virtual int32_t fn_207(int32_t a0, int32_t a1, int32_t a2, int32_t a3);  // 207
    virtual int32_t fn_208();                                                // 208
    virtual int32_t fn_210();                                                // 210
    virtual int32_t randomize_int(int32_t from, int32_t to);                 // 211
    virtual int32_t fn_212(const int32_t* args, size_t argc);  // 212: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t reset_local_timer();                       // 213
    virtual int32_t fn_215(const int32_t* args, size_t argc);  // 215: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_218();                                  // 218
    virtual int32_t fn_219();                                  // 219
    virtual int32_t fn_220();                                  // 220
    virtual int32_t fn_221();                                  // 221
    virtual int32_t fn_222(int32_t a0);                        // 222
    virtual int32_t fn_228(const int32_t* args, size_t argc);  // 228: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_233(const int32_t* args, size_t argc);  // 233: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_235(const int32_t* args, size_t argc);  // 235: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_237(int32_t a0);                        // 237
    virtual int32_t fn_238(int32_t a0);                        // 238
    virtual int32_t fn_239(const int32_t* args, size_t argc);  // 239: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_240(int32_t a0, int32_t a1, int32_t a2, int32_t a3);  // 240
    virtual int32_t fn_242(const int32_t* args, size_t argc);  // 242: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_243(int32_t a0);                        // 243
    virtual int32_t fn_248(int32_t a0, int32_t a1);            // 248
    virtual int32_t fn_249(int32_t a0, int32_t a1);            // 249
    virtual int32_t fn_258(int32_t a0);                        // 258
    virtual int32_t fn_261(const int32_t* args, size_t argc);  // 261: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_270();                                  // 270
    virtual int32_t fn_272(int32_t a0);                        // 272
    virtual int32_t set_input_system(int32_t type);            // 273
    virtual int32_t fn_274(int32_t a0, int32_t a1);            // 274
    virtual int32_t fn_276(int32_t a0);                        // 276
    virtual int32_t fn_277(int32_t a0, int32_t a1);            // 277
    virtual int32_t fn_281(int32_t a0, int32_t a1);            // 281
    virtual int32_t fn_283(const int32_t* args, size_t argc);  // 283: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_285();                                  // 285
    virtual int32_t set_input_sys_2_if_pos_occupied(int32_t position_ptr, int32_t boolean_val);  // 287
    virtual int32_t fn_289(const int32_t* args, size_t argc);   // 289: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_290(int32_t a0);                         // 290
    virtual int32_t fn_291(int32_t a0);                         // 291
    virtual int32_t fn_292();                                   // 292
    virtual int32_t fn_296(int32_t a0, int32_t a1);             // 296
    virtual int32_t is_local_timer_greater_than(int32_t time);  // 297
    virtual int32_t is_local_timer_between(int32_t min_time, int32_t max_time);  // 298
    virtual int32_t open_save_screen(int32_t unknown_int_ptr);                   // 302
    virtual int32_t fn_303(int32_t a0);                                          // 303
    virtual int32_t fn_307(int32_t a0);                                          // 307
    virtual int32_t fn_308();                                                    // 308
    virtual int32_t fn_309(const int32_t* args, size_t argc);  // 309: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_310(const int32_t* args, size_t argc);  // 310: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_311(const int32_t* args, size_t argc);  // 311: nie aufgerufen, Argumentzahl unbekannt
    virtual int32_t fn_312(const int32_t* args, size_t argc);  // 312: nie aufgerufen, Argumentzahl unbekannt

protected:
    // Laufende VM, nur während eines Aufrufs gültig.
    ScriptVm& vm() const { return *vm_; }
    bool has_vm() const { return vm_ != nullptr; }  // false when the engine itself calls a function

private:
    friend class ScriptVm;
    ScriptVm* vm_ = nullptr;
};

// Ruft die Methode zur Funktionsnummer auf. Passt die Argumentzahl nicht zur Tabelle oder ist die Nummer unbekannt,
// geht der Aufruf an unhandled().
int32_t call_game_function(GameApi& api, uint32_t function, const int32_t* args, size_t argc);

}  // namespace silver
