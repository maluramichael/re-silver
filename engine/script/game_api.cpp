#include "script/game_api.h"

#include "script/functions.h"

// Erzeugt aus der Funktionstabelle (engine/script/functions.cpp), einmalig mit einem Hilfsskript.

namespace silver {

int32_t GameApi::unhandled(uint32_t, const int32_t*, size_t) {
    return 0;
}

int32_t GameApi::fn_0(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(0, a, 2);
}
int32_t GameApi::fn_1(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(1, a, 2);
}
int32_t GameApi::fn_2(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(2, a, 1);
}
int32_t GameApi::fn_3() {
    return unhandled(3, nullptr, 0);
}
int32_t GameApi::fn_4(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(4, a, 2);
}
int32_t GameApi::fn_5(const int32_t* args, size_t argc) {
    return unhandled(5, args, argc);
}
int32_t GameApi::add_item_to_char(int32_t char_ptr, int32_t item_type, int32_t is_equiped, int32_t is_dropped) {
    const int32_t a[] = {char_ptr, item_type, is_equiped, is_dropped};
    return unhandled(6, a, 4);
}
int32_t GameApi::save_pos_to_room_memory(int32_t id, int32_t x, int32_t y, int32_t z) {
    const int32_t a[] = {id, x, y, z};
    return unhandled(7, a, 4);
}
int32_t GameApi::create_waypoint(int32_t x, int32_t y, int32_t z) {
    const int32_t a[] = {x, y, z};
    return unhandled(8, a, 3);
}
int32_t GameApi::fn_9(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(9, a, 1);
}
int32_t GameApi::fn_10(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(10, a, 1);
}
int32_t GameApi::fn_11() {
    return unhandled(11, nullptr, 0);
}
int32_t GameApi::fn_12(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    const int32_t a[] = {a0, a1, a2, a3};
    return unhandled(12, a, 4);
}
int32_t GameApi::char_play_attack_anim(int32_t char_ptr, int32_t attack, int32_t pos_ptr, int32_t unknown) {
    const int32_t a[] = {char_ptr, attack, pos_ptr, unknown};
    return unhandled(13, a, 4);
}
int32_t GameApi::remove_face(int32_t pos_ptr) {
    const int32_t a[] = {pos_ptr};
    return unhandled(14, a, 1);
}
int32_t GameApi::set_char_type(int32_t char_ptr, int32_t char_type) {
    const int32_t a[] = {char_ptr, char_type};
    return unhandled(15, a, 2);
}
int32_t GameApi::add_waypoint_to_char(int32_t char_ptr, int32_t waypoint) {
    const int32_t a[] = {char_ptr, waypoint};
    return unhandled(16, a, 2);
}
int32_t GameApi::fn_17(const int32_t* args, size_t argc) {
    return unhandled(17, args, argc);
}
int32_t GameApi::fn_18(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(18, a, 1);
}
int32_t GameApi::fn_19(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(19, a, 1);
}
int32_t GameApi::fn_20(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(20, a, 2);
}
int32_t GameApi::fn_21(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(21, a, 2);
}
int32_t GameApi::is_char_handle_in_level(int32_t char_handle_id) {
    const int32_t a[] = {char_handle_id};
    return unhandled(22, a, 1);
}
int32_t GameApi::fn_23(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(23, a, 2);
}
int32_t GameApi::char_walk_to(int32_t char_ptr, int32_t x, int32_t y, int32_t z) {
    const int32_t a[] = {char_ptr, x, y, z};
    return unhandled(24, a, 4);
}
int32_t GameApi::fn_25(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(25, a, 2);
}
int32_t GameApi::char_walk_to_pos(int32_t char_ptr, int32_t position_ptr) {
    const int32_t a[] = {char_ptr, position_ptr};
    return unhandled(26, a, 2);
}
int32_t GameApi::fn_27(const int32_t* args, size_t argc) {
    return unhandled(27, args, argc);
}
int32_t GameApi::char_shoot_char(int32_t char1_ptr, int32_t char2_ptr) {
    const int32_t a[] = {char1_ptr, char2_ptr};
    return unhandled(28, a, 2);
}
int32_t GameApi::char_shoot_bow(int32_t char_ptr, int32_t position_ptr) {
    const int32_t a[] = {char_ptr, position_ptr};
    return unhandled(29, a, 2);
}
int32_t GameApi::fn_30(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(30, a, 2);
}
int32_t GameApi::fn_31(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(31, a, 2);
}
int32_t GameApi::set_char_running(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(32, a, 1);
}
int32_t GameApi::fn_33(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(33, a, 2);
}
int32_t GameApi::set_char_walking(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(34, a, 1);
}
int32_t GameApi::char_approach_char_pos(int32_t src_char_ptr, int32_t dest_char_ptr, int32_t radius) {
    const int32_t a[] = {src_char_ptr, dest_char_ptr, radius};
    return unhandled(35, a, 3);
}
int32_t GameApi::fn_36(int32_t a0, int32_t a1, int32_t a2) {
    const int32_t a[] = {a0, a1, a2};
    return unhandled(36, a, 3);
}
int32_t GameApi::is_char_standing(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(37, a, 1);
}
int32_t GameApi::fn_38() {
    return unhandled(38, nullptr, 0);
}
int32_t GameApi::fn_39(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(39, a, 1);
}
int32_t GameApi::fn_40(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(40, a, 1);
}
int32_t GameApi::fn_41(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(41, a, 1);
}
int32_t GameApi::fn_42(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(42, a, 2);
}
int32_t GameApi::fn_43(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(43, a, 2);
}
int32_t GameApi::char_exit_door(int32_t char_ptr, int32_t door_number) {
    const int32_t a[] = {char_ptr, door_number};
    return unhandled(44, a, 2);
}
int32_t GameApi::fn_45(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(45, a, 1);
}
int32_t GameApi::fn_46(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(46, a, 2);
}
int32_t GameApi::fn_47(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(47, a, 1);
}
int32_t GameApi::create_item(int32_t item_type) {
    const int32_t a[] = {item_type};
    return unhandled(48, a, 1);
}
int32_t GameApi::fn_49(const int32_t* args, size_t argc) {
    return unhandled(49, args, argc);
}
int32_t GameApi::fn_50(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(50, a, 1);
}
int32_t GameApi::create_char_game_history_link(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(51, a, 1);
}
int32_t GameApi::fn_52(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(52, a, 1);
}
int32_t GameApi::char_turn_to_pos(int32_t char_ptr, int32_t pos_ptr) {
    const int32_t a[] = {char_ptr, pos_ptr};
    return unhandled(53, a, 2);
}
int32_t GameApi::fn_54(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    const int32_t a[] = {a0, a1, a2, a3};
    return unhandled(54, a, 4);
}
int32_t GameApi::fn_55(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(55, a, 2);
}
int32_t GameApi::fn_56(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(56, a, 2);
}
int32_t GameApi::fn_57(const int32_t* args, size_t argc) {
    return unhandled(57, args, argc);
}
int32_t GameApi::fn_58(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(58, a, 1);
}
int32_t GameApi::fn_59(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(59, a, 1);
}
int32_t GameApi::fn_60(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(60, a, 1);
}
int32_t GameApi::fn_61() {
    return unhandled(61, nullptr, 0);
}
int32_t GameApi::fn_62(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(62, a, 1);
}
int32_t GameApi::clear_char_waypoints() {
    return unhandled(63, nullptr, 0);
}
int32_t GameApi::set_door_particle_effect(int32_t door_num, int32_t intensity, int32_t type, int32_t time_length) {
    const int32_t a[] = {door_num, intensity, type, time_length};
    return unhandled(64, a, 4);
}
int32_t GameApi::fn_65(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(65, a, 2);
}
int32_t GameApi::fn_66(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(66, a, 2);
}
int32_t GameApi::kill_char(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(67, a, 1);
}
int32_t GameApi::fn_68() {
    return unhandled(68, nullptr, 0);
}
int32_t GameApi::fn_69(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(69, a, 1);
}
int32_t GameApi::fn_70(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(70, a, 2);
}
int32_t GameApi::fn_71(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(71, a, 2);
}
int32_t GameApi::freeze_enemy(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(72, a, 1);
}
int32_t GameApi::fn_73() {
    return unhandled(73, nullptr, 0);
}
int32_t GameApi::fn_74() {
    return unhandled(74, nullptr, 0);
}
int32_t GameApi::start_dialog(int32_t start_dialog, int32_t end_dialog) {
    const int32_t a[] = {start_dialog, end_dialog};
    return unhandled(75, a, 2);
}
int32_t GameApi::fn_76() {
    return unhandled(76, nullptr, 0);
}
int32_t GameApi::fn_77(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    const int32_t a[] = {a0, a1, a2, a3};
    return unhandled(77, a, 4);
}
int32_t GameApi::fn_78(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(78, a, 1);
}
int32_t GameApi::set_char_init_state(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(79, a, 2);
}
int32_t GameApi::fn_80(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(80, a, 2);
}
int32_t GameApi::set_char_template(int32_t char_ptr, int32_t char_type) {
    const int32_t a[] = {char_ptr, char_type};
    return unhandled(81, a, 2);
}
int32_t GameApi::fn_82(const int32_t* args, size_t argc) {
    return unhandled(82, args, argc);
}
int32_t GameApi::fn_83(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(83, a, 2);
}
int32_t GameApi::fn_84(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(84, a, 2);
}
int32_t GameApi::fn_85(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(85, a, 2);
}
int32_t GameApi::fn_86(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(86, a, 2);
}
int32_t GameApi::fn_87(const int32_t* args, size_t argc) {
    return unhandled(87, args, argc);
}
int32_t GameApi::stop_bgm(int32_t unknown) {
    const int32_t a[] = {unknown};
    return unhandled(88, a, 1);
}
int32_t GameApi::fn_89(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(89, a, 1);
}
int32_t GameApi::fn_90(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(90, a, 1);
}
int32_t GameApi::fn_91(const int32_t* args, size_t argc) {
    return unhandled(91, args, argc);
}
int32_t GameApi::fn_92(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(92, a, 1);
}
int32_t GameApi::fn_93(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(93, a, 1);
}
int32_t GameApi::is_not_force_scrolling() {
    return unhandled(94, nullptr, 0);
}
int32_t GameApi::char_stop(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(95, a, 1);
}
int32_t GameApi::fn_96(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(96, a, 2);
}
int32_t GameApi::char_remove_magic_and_weapons(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(97, a, 1);
}
int32_t GameApi::alloc_space_in_general_heap() {
    return unhandled(98, nullptr, 0);
}
int32_t GameApi::fn_99(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(99, a, 2);
}
int32_t GameApi::fn_100(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    const int32_t a[] = {a0, a1, a2, a3};
    return unhandled(100, a, 4);
}
int32_t GameApi::fn_101(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(101, a, 2);
}
int32_t GameApi::get_char_handle_id(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(102, a, 1);
}
int32_t GameApi::get_char_pos(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(103, a, 1);
}
int32_t GameApi::fn_104(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(104, a, 1);
}
int32_t GameApi::get_char_handle(int32_t char_handle_id) {
    const int32_t a[] = {char_handle_id};
    return unhandled(105, a, 1);
}
int32_t GameApi::get_char_movement_ptr(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(106, a, 1);
}
int32_t GameApi::fn_107(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(107, a, 2);
}
int32_t GameApi::fn_108(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(108, a, 1);
}
int32_t GameApi::fn_109() {
    return unhandled(109, nullptr, 0);
}
int32_t GameApi::load_next_dialog(int32_t dialog_name_ptr_1, int32_t dialog_name_ptr_2) {
    const int32_t a[] = {dialog_name_ptr_1, dialog_name_ptr_2};
    return unhandled(110, a, 2);
}
int32_t GameApi::fn_111() {
    return unhandled(111, nullptr, 0);
}
int32_t GameApi::get_david_char() {
    return unhandled(112, nullptr, 0);
}
int32_t GameApi::fn_113(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    const int32_t a[] = {a0, a1, a2, a3};
    return unhandled(113, a, 4);
}
int32_t GameApi::get_selected_hero() {
    return unhandled(114, nullptr, 0);
}
int32_t GameApi::fn_115() {
    return unhandled(115, nullptr, 0);
}
int32_t GameApi::fn_116() {
    return unhandled(116, nullptr, 0);
}
int32_t GameApi::fn_117(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    const int32_t a[] = {a0, a1, a2, a3};
    return unhandled(117, a, 4);
}
int32_t GameApi::get_input_sys() {
    return unhandled(118, nullptr, 0);
}
int32_t GameApi::get_char_x(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(119, a, 1);
}
int32_t GameApi::get_char_y(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(120, a, 1);
}
int32_t GameApi::get_char_z(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(121, a, 1);
}
int32_t GameApi::fn_122(const int32_t* args, size_t argc) {
    return unhandled(122, args, argc);
}
int32_t GameApi::fn_123(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(123, a, 1);
}
int32_t GameApi::fn_124(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    const int32_t a[] = {a0, a1, a2, a3};
    return unhandled(124, a, 4);
}
int32_t GameApi::fn_125(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(125, a, 1);
}
int32_t GameApi::get_next_char_from_list() {
    return unhandled(126, nullptr, 0);
}
int32_t GameApi::fn_127(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(127, a, 2);
}
int32_t GameApi::fn_128(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(128, a, 1);
}
int32_t GameApi::get_num_of_enemies() {
    return unhandled(129, nullptr, 0);
}
int32_t GameApi::fn_130(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(130, a, 2);
}
int32_t GameApi::fn_131(const int32_t* args, size_t argc) {
    return unhandled(131, args, argc);
}
int32_t GameApi::fn_132(const int32_t* args, size_t argc) {
    return unhandled(132, args, argc);
}
int32_t GameApi::fn_133() {
    return unhandled(133, nullptr, 0);
}
int32_t GameApi::fn_134() {
    return unhandled(134, nullptr, 0);
}
int32_t GameApi::fn_135(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(135, a, 1);
}
int32_t GameApi::fn_136(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(136, a, 1);
}
int32_t GameApi::fn_137(const int32_t* args, size_t argc) {
    return unhandled(137, args, argc);
}
int32_t GameApi::fn_138(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(138, a, 1);
}
int32_t GameApi::fn_139() {
    return unhandled(139, nullptr, 0);
}
int32_t GameApi::fn_140(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(140, a, 1);
}
int32_t GameApi::fn_141(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(141, a, 2);
}
int32_t GameApi::fn_142() {
    return unhandled(142, nullptr, 0);
}
int32_t GameApi::fn_143(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(143, a, 1);
}
int32_t GameApi::fn_144() {
    return unhandled(144, nullptr, 0);
}
int32_t GameApi::fn_145(const int32_t* args, size_t argc) {
    return unhandled(145, args, argc);
}
int32_t GameApi::fn_146(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    const int32_t a[] = {a0, a1, a2, a3};
    return unhandled(146, a, 4);
}
int32_t GameApi::create_char(int32_t pos_ptr, int32_t char_string_id, int32_t face_direction_radius_counter_clockwise,
                             int32_t init_state) {
    const int32_t a[] = {pos_ptr, char_string_id, face_direction_radius_counter_clockwise, init_state};
    return unhandled(147, a, 4);
}
int32_t GameApi::fn_148(int32_t a0, int32_t a1, int32_t a2) {
    const int32_t a[] = {a0, a1, a2};
    return unhandled(148, a, 3);
}
int32_t GameApi::fn_149(int32_t a0, int32_t a1, int32_t a2) {
    const int32_t a[] = {a0, a1, a2};
    return unhandled(149, a, 3);
}
int32_t GameApi::create_enemy_through_door(int32_t enemy_type, int32_t id, int32_t door,
                                           int32_t face_direction_radius_counter_clockwise) {
    const int32_t a[] = {enemy_type, id, door, face_direction_radius_counter_clockwise};
    return unhandled(150, a, 4);
}
int32_t GameApi::create_enemy(int32_t enemy_type, int32_t id, int32_t position_ptr,
                              int32_t face_direction_radius_counter_clockwise) {
    const int32_t a[] = {enemy_type, id, position_ptr, face_direction_radius_counter_clockwise};
    return unhandled(151, a, 4);
}
int32_t GameApi::fn_152(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(152, a, 2);
}
int32_t GameApi::fn_153(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(153, a, 2);
}
int32_t GameApi::put_item_in_position(int32_t position_ptr, int32_t item_id, int32_t flag1, int32_t flag2) {
    const int32_t a[] = {position_ptr, item_id, flag1, flag2};
    return unhandled(154, a, 4);
}
int32_t GameApi::fn_155(int32_t a0, int32_t a1, int32_t a2) {
    const int32_t a[] = {a0, a1, a2};
    return unhandled(155, a, 3);
}
int32_t GameApi::fn_156(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(156, a, 2);
}
int32_t GameApi::fn_157(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    const int32_t a[] = {a0, a1, a2, a3};
    return unhandled(157, a, 4);
}
int32_t GameApi::fn_158(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(158, a, 1);
}
int32_t GameApi::fn_159(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(159, a, 2);
}
int32_t GameApi::play_2d_anim(int32_t anim_name_ptr, int32_t on_repeat, int32_t a2, int32_t play_flag_ptr) {
    const int32_t a[] = {anim_name_ptr, on_repeat, a2, play_flag_ptr};
    return unhandled(160, a, 4);
}
int32_t GameApi::fn_161(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(161, a, 1);
}
int32_t GameApi::play_loaded_sound(int32_t sound_num, int32_t mode, int32_t sound_set, int32_t pos_ptr) {
    const int32_t a[] = {sound_num, mode, sound_set, pos_ptr};
    return unhandled(162, a, 4);
}
int32_t GameApi::fn_163(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(163, a, 1);
}
int32_t GameApi::run_enemy_generator(int32_t runtime_script_ptr, int32_t time_delay) {
    const int32_t a[] = {runtime_script_ptr, time_delay};
    return unhandled(164, a, 2);
}
int32_t GameApi::run_wandering_generator(int32_t runtime_script_ptr, int32_t time_delay) {
    const int32_t a[] = {runtime_script_ptr, time_delay};
    return unhandled(165, a, 2);
}
int32_t GameApi::fn_166(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(166, a, 1);
}
int32_t GameApi::fn_167(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(167, a, 2);
}
int32_t GameApi::is_char_at_pos(int32_t char_ptr, int32_t pos_ptr, int32_t radius) {
    const int32_t a[] = {char_ptr, pos_ptr, radius};
    return unhandled(168, a, 3);
}
int32_t GameApi::fn_169(const int32_t* args, size_t argc) {
    return unhandled(169, args, argc);
}
int32_t GameApi::fn_170(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(170, a, 1);
}
int32_t GameApi::fn_171(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(171, a, 2);
}
int32_t GameApi::fn_172(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(172, a, 1);
}
int32_t GameApi::fn_173(const int32_t* args, size_t argc) {
    return unhandled(173, args, argc);
}
int32_t GameApi::get_char_item_if_equiped(int32_t char_ptr, int32_t item_type) {
    const int32_t a[] = {char_ptr, item_type};
    return unhandled(174, a, 2);
}
int32_t GameApi::fn_175(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(175, a, 1);
}
int32_t GameApi::get_char_item_if_exists(int32_t char_ptr, int32_t item_type) {
    const int32_t a[] = {char_ptr, item_type};
    return unhandled(176, a, 2);
}
int32_t GameApi::fn_177() {
    return unhandled(177, nullptr, 0);
}
int32_t GameApi::remove_char(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(178, a, 1);
}
int32_t GameApi::fn_179(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(179, a, 2);
}
int32_t GameApi::fn_180(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(180, a, 1);
}
int32_t GameApi::remove_item_from_pie(int32_t item_ptr) {
    const int32_t a[] = {item_ptr};
    return unhandled(181, a, 1);
}
int32_t GameApi::fn_182(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(182, a, 2);
}
int32_t GameApi::load_anim(int32_t anim_name_ptr) {
    const int32_t a[] = {anim_name_ptr};
    return unhandled(183, a, 1);
}
int32_t GameApi::load_item(int32_t item_type) {
    const int32_t a[] = {item_type};
    return unhandled(184, a, 1);
}
int32_t GameApi::fn_185(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(185, a, 1);
}
int32_t GameApi::fn_186(const int32_t* args, size_t argc) {
    return unhandled(186, args, argc);
}
int32_t GameApi::load_char_anim(int32_t char_ptr, int32_t anim_table) {
    const int32_t a[] = {char_ptr, anim_table};
    return unhandled(187, a, 2);
}
int32_t GameApi::load_char(int32_t char_name_ptr) {
    const int32_t a[] = {char_name_ptr};
    return unhandled(188, a, 1);
}
int32_t GameApi::load_sound_set(int32_t sound_num) {
    const int32_t a[] = {sound_num};
    return unhandled(189, a, 1);
}
int32_t GameApi::fn_190(const int32_t* args, size_t argc) {
    return unhandled(190, args, argc);
}
int32_t GameApi::fn_191(int32_t a0, int32_t a1, int32_t a2) {
    const int32_t a[] = {a0, a1, a2};
    return unhandled(191, a, 3);
}
int32_t GameApi::fn_192(int32_t a0, int32_t a1, int32_t a2) {
    const int32_t a[] = {a0, a1, a2};
    return unhandled(192, a, 3);
}
int32_t GameApi::fn_193(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    const int32_t a[] = {a0, a1, a2, a3};
    return unhandled(193, a, 4);
}
int32_t GameApi::fn_194(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(194, a, 2);
}
int32_t GameApi::fn_195() {
    return unhandled(195, nullptr, 0);
}
int32_t GameApi::fn_196(const int32_t* args, size_t argc) {
    return unhandled(196, args, argc);
}
int32_t GameApi::fn_197(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(197, a, 1);
}
int32_t GameApi::fly_to_pos(int32_t char_ptr, int32_t is_run, int32_t pos_ptr) {
    const int32_t a[] = {char_ptr, is_run, pos_ptr};
    return unhandled(198, a, 3);
}
int32_t GameApi::char_attack(int32_t src_char, int32_t dest_char) {
    const int32_t a[] = {src_char, dest_char};
    return unhandled(199, a, 2);
}
int32_t GameApi::play_bgm(int32_t name_ptr) {
    const int32_t a[] = {name_ptr};
    return unhandled(200, a, 1);
}
int32_t GameApi::fn_201() {
    return unhandled(201, nullptr, 0);
}
int32_t GameApi::fn_202(int32_t a0, int32_t a1, int32_t a2) {
    const int32_t a[] = {a0, a1, a2};
    return unhandled(202, a, 3);
}
int32_t GameApi::fn_203(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(203, a, 1);
}
int32_t GameApi::fn_204(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(204, a, 1);
}
int32_t GameApi::log_string(int32_t some_string) {
    const int32_t a[] = {some_string};
    return unhandled(205, a, 1);
}
int32_t GameApi::log_var(int32_t some_var) {
    const int32_t a[] = {some_var};
    return unhandled(206, a, 1);
}
int32_t GameApi::fn_207(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    const int32_t a[] = {a0, a1, a2, a3};
    return unhandled(207, a, 4);
}
int32_t GameApi::fn_208() {
    return unhandled(208, nullptr, 0);
}
int32_t GameApi::fn_209(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(209, a, 1);
}
int32_t GameApi::fn_210() {
    return unhandled(210, nullptr, 0);
}
int32_t GameApi::randomize_int(int32_t from, int32_t to) {
    const int32_t a[] = {from, to};
    return unhandled(211, a, 2);
}
int32_t GameApi::fn_212(const int32_t* args, size_t argc) {
    return unhandled(212, args, argc);
}
int32_t GameApi::reset_local_timer() {
    return unhandled(213, nullptr, 0);
}
int32_t GameApi::fn_214(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(214, a, 1);
}
int32_t GameApi::fn_215(const int32_t* args, size_t argc) {
    return unhandled(215, args, argc);
}
int32_t GameApi::load_pos_from_room_memory(int32_t id, int32_t unpack_memory_location) {
    const int32_t a[] = {id, unpack_memory_location};
    return unhandled(216, a, 2);
}
int32_t GameApi::fn_217(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(217, a, 1);
}
int32_t GameApi::fn_218() {
    return unhandled(218, nullptr, 0);
}
int32_t GameApi::fn_219() {
    return unhandled(219, nullptr, 0);
}
int32_t GameApi::fn_220() {
    return unhandled(220, nullptr, 0);
}
int32_t GameApi::fn_221() {
    return unhandled(221, nullptr, 0);
}
int32_t GameApi::fn_222(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(222, a, 1);
}
int32_t GameApi::resume_conversation() {
    return unhandled(223, nullptr, 0);
}
int32_t GameApi::fn_224(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(224, a, 2);
}
int32_t GameApi::fn_225(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(225, a, 2);
}
int32_t GameApi::fn_226(int32_t a0, int32_t a1, int32_t a2) {
    const int32_t a[] = {a0, a1, a2};
    return unhandled(226, a, 3);
}
int32_t GameApi::chars_face_opposite(int32_t char1_ptr, int32_t char2_ptr) {
    const int32_t a[] = {char1_ptr, char2_ptr};
    return unhandled(227, a, 2);
}
int32_t GameApi::fn_228(const int32_t* args, size_t argc) {
    return unhandled(228, args, argc);
}
int32_t GameApi::toggle_or_use_char_item(int32_t char_ptr, int32_t item_ptr) {
    const int32_t a[] = {char_ptr, item_ptr};
    return unhandled(229, a, 2);
}
int32_t GameApi::fn_230(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    const int32_t a[] = {a0, a1, a2, a3};
    return unhandled(230, a, 4);
}
int32_t GameApi::fn_231(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(231, a, 2);
}
int32_t GameApi::play_tele_effect_at_pos(int32_t position_ptr, int32_t num) {
    const int32_t a[] = {position_ptr, num};
    return unhandled(232, a, 2);
}
int32_t GameApi::fn_233(const int32_t* args, size_t argc) {
    return unhandled(233, args, argc);
}
int32_t GameApi::fn_234(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(234, a, 1);
}
int32_t GameApi::fn_235(const int32_t* args, size_t argc) {
    return unhandled(235, args, argc);
}
int32_t GameApi::fn_236(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    const int32_t a[] = {a0, a1, a2, a3};
    return unhandled(236, a, 4);
}
int32_t GameApi::fn_237(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(237, a, 1);
}
int32_t GameApi::fn_238(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(238, a, 1);
}
int32_t GameApi::fn_239(const int32_t* args, size_t argc) {
    return unhandled(239, args, argc);
}
int32_t GameApi::fn_240(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    const int32_t a[] = {a0, a1, a2, a3};
    return unhandled(240, a, 4);
}
int32_t GameApi::fn_241(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(241, a, 2);
}
int32_t GameApi::fn_242(const int32_t* args, size_t argc) {
    return unhandled(242, args, argc);
}
int32_t GameApi::fn_243(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(243, a, 1);
}
int32_t GameApi::play_3d_fx(int32_t fx_name, int32_t pos_ptr1, int32_t pos_ptr2, int32_t duration) {
    const int32_t a[] = {fx_name, pos_ptr1, pos_ptr2, duration};
    return unhandled(244, a, 4);
}
int32_t GameApi::fn_245(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(245, a, 1);
}
int32_t GameApi::apply_effect_on_char(int32_t src_fx_ptr, int32_t set, int32_t num, int32_t char_ptr) {
    const int32_t a[] = {src_fx_ptr, set, num, char_ptr};
    return unhandled(246, a, 4);
}
int32_t GameApi::fn_247(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(247, a, 2);
}
int32_t GameApi::fn_248(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(248, a, 2);
}
int32_t GameApi::fn_249(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(249, a, 2);
}
int32_t GameApi::fn_250(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(250, a, 1);
}
int32_t GameApi::fn_251(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(251, a, 2);
}
int32_t GameApi::fn_252(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(252, a, 1);
}
int32_t GameApi::fn_253(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(253, a, 2);
}
int32_t GameApi::fn_254(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(254, a, 1);
}
int32_t GameApi::force_scroll_to_pos(int32_t pos_ptr) {
    const int32_t a[] = {pos_ptr};
    return unhandled(255, a, 1);
}
int32_t GameApi::fn_256(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(256, a, 1);
}
int32_t GameApi::fn_257(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(257, a, 1);
}
int32_t GameApi::fn_258(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(258, a, 1);
}
int32_t GameApi::fn_259(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(259, a, 1);
}
int32_t GameApi::fn_260(int32_t a0, int32_t a1, int32_t a2) {
    const int32_t a[] = {a0, a1, a2};
    return unhandled(260, a, 3);
}
int32_t GameApi::fn_261(const int32_t* args, size_t argc) {
    return unhandled(261, args, argc);
}
int32_t GameApi::fn_262(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    const int32_t a[] = {a0, a1, a2, a3};
    return unhandled(262, a, 4);
}
int32_t GameApi::play_char_ai_script(int32_t char_ptr, int32_t anim_table_ptr) {
    const int32_t a[] = {char_ptr, anim_table_ptr};
    return unhandled(263, a, 2);
}
int32_t GameApi::fn_264(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(264, a, 1);
}
int32_t GameApi::fn_265(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(265, a, 2);
}
int32_t GameApi::set_char_lvl(int32_t char_ptr, int32_t lvl) {
    const int32_t a[] = {char_ptr, lvl};
    return unhandled(266, a, 2);
}
int32_t GameApi::char_teleport_to_pos(int32_t char_ptr, int32_t position_ptr, int32_t unknown) {
    const int32_t a[] = {char_ptr, position_ptr, unknown};
    return unhandled(267, a, 3);
}
int32_t GameApi::fn_268(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(268, a, 2);
}
int32_t GameApi::load_dialog_by_number(int32_t dialog_name_ptr_1, int32_t dialog_name_ptr_2, int32_t dialog) {
    const int32_t a[] = {dialog_name_ptr_1, dialog_name_ptr_2, dialog};
    return unhandled(269, a, 3);
}
int32_t GameApi::fn_270() {
    return unhandled(270, nullptr, 0);
}
int32_t GameApi::fn_271(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(271, a, 2);
}
int32_t GameApi::fn_272(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(272, a, 1);
}
int32_t GameApi::set_input_system(int32_t type) {
    const int32_t a[] = {type};
    return unhandled(273, a, 1);
}
int32_t GameApi::fn_274(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(274, a, 2);
}
int32_t GameApi::fn_275(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(275, a, 2);
}
int32_t GameApi::fn_276(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(276, a, 1);
}
int32_t GameApi::fn_277(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(277, a, 2);
}
int32_t GameApi::fn_278(int32_t a0, int32_t a1, int32_t a2) {
    const int32_t a[] = {a0, a1, a2};
    return unhandled(278, a, 3);
}
int32_t GameApi::set_scene_overwrite_act(int32_t zone_name, int32_t room_name, int32_t door) {
    const int32_t a[] = {zone_name, room_name, door};
    return unhandled(279, a, 3);
}
int32_t GameApi::fn_280(int32_t a0, int32_t a1, int32_t a2) {
    const int32_t a[] = {a0, a1, a2};
    return unhandled(280, a, 3);
}
int32_t GameApi::fn_281(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(281, a, 2);
}
int32_t GameApi::fn_282(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(282, a, 2);
}
int32_t GameApi::fn_283(const int32_t* args, size_t argc) {
    return unhandled(283, args, argc);
}
int32_t GameApi::set_sound_volume(int32_t sound_ptr, int32_t volume) {
    const int32_t a[] = {sound_ptr, volume};
    return unhandled(284, a, 2);
}
int32_t GameApi::fn_285() {
    return unhandled(285, nullptr, 0);
}
int32_t GameApi::remove_effect(int32_t effect_ptr) {
    const int32_t a[] = {effect_ptr};
    return unhandled(286, a, 1);
}
int32_t GameApi::set_input_sys_2_if_pos_occupied(int32_t position_ptr, int32_t boolean_val) {
    const int32_t a[] = {position_ptr, boolean_val};
    return unhandled(287, a, 2);
}
int32_t GameApi::fn_288(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(288, a, 2);
}
int32_t GameApi::fn_289(const int32_t* args, size_t argc) {
    return unhandled(289, args, argc);
}
int32_t GameApi::fn_290(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(290, a, 1);
}
int32_t GameApi::fn_291(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(291, a, 1);
}
int32_t GameApi::fn_292() {
    return unhandled(292, nullptr, 0);
}
int32_t GameApi::stop_playing_sound(int32_t sound_ptr) {
    const int32_t a[] = {sound_ptr};
    return unhandled(293, a, 1);
}
int32_t GameApi::fn_294(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(294, a, 1);
}
int32_t GameApi::fn_295(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(295, a, 1);
}
int32_t GameApi::fn_296(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(296, a, 2);
}
int32_t GameApi::is_local_timer_greater_than(int32_t time) {
    const int32_t a[] = {time};
    return unhandled(297, a, 1);
}
int32_t GameApi::is_local_timer_between(int32_t min_time, int32_t max_time) {
    const int32_t a[] = {min_time, max_time};
    return unhandled(298, a, 2);
}
int32_t GameApi::fn_299(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(299, a, 2);
}
int32_t GameApi::play_char_anim(int32_t char_ptr, int32_t anim_name_ptr, int32_t unknown) {
    const int32_t a[] = {char_ptr, anim_name_ptr, unknown};
    return unhandled(300, a, 3);
}
int32_t GameApi::fn_301(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(301, a, 1);
}
int32_t GameApi::open_save_screen(int32_t unknown_int_ptr) {
    const int32_t a[] = {unknown_int_ptr};
    return unhandled(302, a, 1);
}
int32_t GameApi::fn_303(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(303, a, 1);
}
int32_t GameApi::char_unfollow_char(int32_t char_ptr) {
    const int32_t a[] = {char_ptr};
    return unhandled(304, a, 1);
}
int32_t GameApi::char_follow_char(int32_t char1_ptr, int32_t char2_ptr) {
    const int32_t a[] = {char1_ptr, char2_ptr};
    return unhandled(305, a, 2);
}
int32_t GameApi::fn_306(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return unhandled(306, a, 2);
}
int32_t GameApi::fn_307(int32_t a0) {
    const int32_t a[] = {a0};
    return unhandled(307, a, 1);
}
int32_t GameApi::fn_308() {
    return unhandled(308, nullptr, 0);
}
int32_t GameApi::fn_309(const int32_t* args, size_t argc) {
    return unhandled(309, args, argc);
}
int32_t GameApi::fn_310(const int32_t* args, size_t argc) {
    return unhandled(310, args, argc);
}
int32_t GameApi::fn_311(const int32_t* args, size_t argc) {
    return unhandled(311, args, argc);
}
int32_t GameApi::fn_312(const int32_t* args, size_t argc) {
    return unhandled(312, args, argc);
}

int32_t call_game_function(GameApi& api, uint32_t function, const int32_t* a, size_t argc) {
    const FunctionInfo* info = function_info(function);
    if (!info || (info->args >= 0 && size_t(info->args) != argc)) return api.unhandled(function, a, argc);
    switch (function) {
        case 0:
            return api.fn_0(a[0], a[1]);
        case 1:
            return api.fn_1(a[0], a[1]);
        case 2:
            return api.fn_2(a[0]);
        case 3:
            return api.fn_3();
        case 4:
            return api.fn_4(a[0], a[1]);
        case 5:
            return api.fn_5(a, argc);
        case 6:
            return api.add_item_to_char(a[0], a[1], a[2], a[3]);
        case 7:
            return api.save_pos_to_room_memory(a[0], a[1], a[2], a[3]);
        case 8:
            return api.create_waypoint(a[0], a[1], a[2]);
        case 9:
            return api.fn_9(a[0]);
        case 10:
            return api.fn_10(a[0]);
        case 11:
            return api.fn_11();
        case 12:
            return api.fn_12(a[0], a[1], a[2], a[3]);
        case 13:
            return api.char_play_attack_anim(a[0], a[1], a[2], a[3]);
        case 14:
            return api.remove_face(a[0]);
        case 15:
            return api.set_char_type(a[0], a[1]);
        case 16:
            return api.add_waypoint_to_char(a[0], a[1]);
        case 17:
            return api.fn_17(a, argc);
        case 18:
            return api.fn_18(a[0]);
        case 19:
            return api.fn_19(a[0]);
        case 20:
            return api.fn_20(a[0], a[1]);
        case 21:
            return api.fn_21(a[0], a[1]);
        case 22:
            return api.is_char_handle_in_level(a[0]);
        case 23:
            return api.fn_23(a[0], a[1]);
        case 24:
            return api.char_walk_to(a[0], a[1], a[2], a[3]);
        case 25:
            return api.fn_25(a[0], a[1]);
        case 26:
            return api.char_walk_to_pos(a[0], a[1]);
        case 27:
            return api.fn_27(a, argc);
        case 28:
            return api.char_shoot_char(a[0], a[1]);
        case 29:
            return api.char_shoot_bow(a[0], a[1]);
        case 30:
            return api.fn_30(a[0], a[1]);
        case 31:
            return api.fn_31(a[0], a[1]);
        case 32:
            return api.set_char_running(a[0]);
        case 33:
            return api.fn_33(a[0], a[1]);
        case 34:
            return api.set_char_walking(a[0]);
        case 35:
            return api.char_approach_char_pos(a[0], a[1], a[2]);
        case 36:
            return api.fn_36(a[0], a[1], a[2]);
        case 37:
            return api.is_char_standing(a[0]);
        case 38:
            return api.fn_38();
        case 39:
            return api.fn_39(a[0]);
        case 40:
            return api.fn_40(a[0]);
        case 41:
            return api.fn_41(a[0]);
        case 42:
            return api.fn_42(a[0], a[1]);
        case 43:
            return api.fn_43(a[0], a[1]);
        case 44:
            return api.char_exit_door(a[0], a[1]);
        case 45:
            return api.fn_45(a[0]);
        case 46:
            return api.fn_46(a[0], a[1]);
        case 47:
            return api.fn_47(a[0]);
        case 48:
            return api.create_item(a[0]);
        case 49:
            return api.fn_49(a, argc);
        case 50:
            return api.fn_50(a[0]);
        case 51:
            return api.create_char_game_history_link(a[0]);
        case 52:
            return api.fn_52(a[0]);
        case 53:
            return api.char_turn_to_pos(a[0], a[1]);
        case 54:
            return api.fn_54(a[0], a[1], a[2], a[3]);
        case 55:
            return api.fn_55(a[0], a[1]);
        case 56:
            return api.fn_56(a[0], a[1]);
        case 57:
            return api.fn_57(a, argc);
        case 58:
            return api.fn_58(a[0]);
        case 59:
            return api.fn_59(a[0]);
        case 60:
            return api.fn_60(a[0]);
        case 61:
            return api.fn_61();
        case 62:
            return api.fn_62(a[0]);
        case 63:
            return api.clear_char_waypoints();
        case 64:
            return api.set_door_particle_effect(a[0], a[1], a[2], a[3]);
        case 65:
            return api.fn_65(a[0], a[1]);
        case 66:
            return api.fn_66(a[0], a[1]);
        case 67:
            return api.kill_char(a[0]);
        case 68:
            return api.fn_68();
        case 69:
            return api.fn_69(a[0]);
        case 70:
            return api.fn_70(a[0], a[1]);
        case 71:
            return api.fn_71(a[0], a[1]);
        case 72:
            return api.freeze_enemy(a[0]);
        case 73:
            return api.fn_73();
        case 74:
            return api.fn_74();
        case 75:
            return api.start_dialog(a[0], a[1]);
        case 76:
            return api.fn_76();
        case 77:
            return api.fn_77(a[0], a[1], a[2], a[3]);
        case 78:
            return api.fn_78(a[0]);
        case 79:
            return api.set_char_init_state(a[0], a[1]);
        case 80:
            return api.fn_80(a[0], a[1]);
        case 81:
            return api.set_char_template(a[0], a[1]);
        case 82:
            return api.fn_82(a, argc);
        case 83:
            return api.fn_83(a[0], a[1]);
        case 84:
            return api.fn_84(a[0], a[1]);
        case 85:
            return api.fn_85(a[0], a[1]);
        case 86:
            return api.fn_86(a[0], a[1]);
        case 87:
            return api.fn_87(a, argc);
        case 88:
            return api.stop_bgm(a[0]);
        case 89:
            return api.fn_89(a[0]);
        case 90:
            return api.fn_90(a[0]);
        case 91:
            return api.fn_91(a, argc);
        case 92:
            return api.fn_92(a[0]);
        case 93:
            return api.fn_93(a[0]);
        case 94:
            return api.is_not_force_scrolling();
        case 95:
            return api.char_stop(a[0]);
        case 96:
            return api.fn_96(a[0], a[1]);
        case 97:
            return api.char_remove_magic_and_weapons(a[0]);
        case 98:
            return api.alloc_space_in_general_heap();
        case 99:
            return api.fn_99(a[0], a[1]);
        case 100:
            return api.fn_100(a[0], a[1], a[2], a[3]);
        case 101:
            return api.fn_101(a[0], a[1]);
        case 102:
            return api.get_char_handle_id(a[0]);
        case 103:
            return api.get_char_pos(a[0]);
        case 104:
            return api.fn_104(a[0]);
        case 105:
            return api.get_char_handle(a[0]);
        case 106:
            return api.get_char_movement_ptr(a[0]);
        case 107:
            return api.fn_107(a[0], a[1]);
        case 108:
            return api.fn_108(a[0]);
        case 109:
            return api.fn_109();
        case 110:
            return api.load_next_dialog(a[0], a[1]);
        case 111:
            return api.fn_111();
        case 112:
            return api.get_david_char();
        case 113:
            return api.fn_113(a[0], a[1], a[2], a[3]);
        case 114:
            return api.get_selected_hero();
        case 115:
            return api.fn_115();
        case 116:
            return api.fn_116();
        case 117:
            return api.fn_117(a[0], a[1], a[2], a[3]);
        case 118:
            return api.get_input_sys();
        case 119:
            return api.get_char_x(a[0]);
        case 120:
            return api.get_char_y(a[0]);
        case 121:
            return api.get_char_z(a[0]);
        case 122:
            return api.fn_122(a, argc);
        case 123:
            return api.fn_123(a[0]);
        case 124:
            return api.fn_124(a[0], a[1], a[2], a[3]);
        case 125:
            return api.fn_125(a[0]);
        case 126:
            return api.get_next_char_from_list();
        case 127:
            return api.fn_127(a[0], a[1]);
        case 128:
            return api.fn_128(a[0]);
        case 129:
            return api.get_num_of_enemies();
        case 130:
            return api.fn_130(a[0], a[1]);
        case 131:
            return api.fn_131(a, argc);
        case 132:
            return api.fn_132(a, argc);
        case 133:
            return api.fn_133();
        case 134:
            return api.fn_134();
        case 135:
            return api.fn_135(a[0]);
        case 136:
            return api.fn_136(a[0]);
        case 137:
            return api.fn_137(a, argc);
        case 138:
            return api.fn_138(a[0]);
        case 139:
            return api.fn_139();
        case 140:
            return api.fn_140(a[0]);
        case 141:
            return api.fn_141(a[0], a[1]);
        case 142:
            return api.fn_142();
        case 143:
            return api.fn_143(a[0]);
        case 144:
            return api.fn_144();
        case 145:
            return api.fn_145(a, argc);
        case 146:
            return api.fn_146(a[0], a[1], a[2], a[3]);
        case 147:
            return api.create_char(a[0], a[1], a[2], a[3]);
        case 148:
            return api.fn_148(a[0], a[1], a[2]);
        case 149:
            return api.fn_149(a[0], a[1], a[2]);
        case 150:
            return api.create_enemy_through_door(a[0], a[1], a[2], a[3]);
        case 151:
            return api.create_enemy(a[0], a[1], a[2], a[3]);
        case 152:
            return api.fn_152(a[0], a[1]);
        case 153:
            return api.fn_153(a[0], a[1]);
        case 154:
            return api.put_item_in_position(a[0], a[1], a[2], a[3]);
        case 155:
            return api.fn_155(a[0], a[1], a[2]);
        case 156:
            return api.fn_156(a[0], a[1]);
        case 157:
            return api.fn_157(a[0], a[1], a[2], a[3]);
        case 158:
            return api.fn_158(a[0]);
        case 159:
            return api.fn_159(a[0], a[1]);
        case 160:
            return api.play_2d_anim(a[0], a[1], a[2], a[3]);
        case 161:
            return api.fn_161(a[0]);
        case 162:
            return api.play_loaded_sound(a[0], a[1], a[2], a[3]);
        case 163:
            return api.fn_163(a[0]);
        case 164:
            return api.run_enemy_generator(a[0], a[1]);
        case 165:
            return api.run_wandering_generator(a[0], a[1]);
        case 166:
            return api.fn_166(a[0]);
        case 167:
            return api.fn_167(a[0], a[1]);
        case 168:
            return api.is_char_at_pos(a[0], a[1], a[2]);
        case 169:
            return api.fn_169(a, argc);
        case 170:
            return api.fn_170(a[0]);
        case 171:
            return api.fn_171(a[0], a[1]);
        case 172:
            return api.fn_172(a[0]);
        case 173:
            return api.fn_173(a, argc);
        case 174:
            return api.get_char_item_if_equiped(a[0], a[1]);
        case 175:
            return api.fn_175(a[0]);
        case 176:
            return api.get_char_item_if_exists(a[0], a[1]);
        case 177:
            return api.fn_177();
        case 178:
            return api.remove_char(a[0]);
        case 179:
            return api.fn_179(a[0], a[1]);
        case 180:
            return api.fn_180(a[0]);
        case 181:
            return api.remove_item_from_pie(a[0]);
        case 182:
            return api.fn_182(a[0], a[1]);
        case 183:
            return api.load_anim(a[0]);
        case 184:
            return api.load_item(a[0]);
        case 185:
            return api.fn_185(a[0]);
        case 186:
            return api.fn_186(a, argc);
        case 187:
            return api.load_char_anim(a[0], a[1]);
        case 188:
            return api.load_char(a[0]);
        case 189:
            return api.load_sound_set(a[0]);
        case 190:
            return api.fn_190(a, argc);
        case 191:
            return api.fn_191(a[0], a[1], a[2]);
        case 192:
            return api.fn_192(a[0], a[1], a[2]);
        case 193:
            return api.fn_193(a[0], a[1], a[2], a[3]);
        case 194:
            return api.fn_194(a[0], a[1]);
        case 195:
            return api.fn_195();
        case 196:
            return api.fn_196(a, argc);
        case 197:
            return api.fn_197(a[0]);
        case 198:
            return api.fly_to_pos(a[0], a[1], a[2]);
        case 199:
            return api.char_attack(a[0], a[1]);
        case 200:
            return api.play_bgm(a[0]);
        case 201:
            return api.fn_201();
        case 202:
            return api.fn_202(a[0], a[1], a[2]);
        case 203:
            return api.fn_203(a[0]);
        case 204:
            return api.fn_204(a[0]);
        case 205:
            return api.log_string(a[0]);
        case 206:
            return api.log_var(a[0]);
        case 207:
            return api.fn_207(a[0], a[1], a[2], a[3]);
        case 208:
            return api.fn_208();
        case 209:
            return api.fn_209(a[0]);
        case 210:
            return api.fn_210();
        case 211:
            return api.randomize_int(a[0], a[1]);
        case 212:
            return api.fn_212(a, argc);
        case 213:
            return api.reset_local_timer();
        case 214:
            return api.fn_214(a[0]);
        case 215:
            return api.fn_215(a, argc);
        case 216:
            return api.load_pos_from_room_memory(a[0], a[1]);
        case 217:
            return api.fn_217(a[0]);
        case 218:
            return api.fn_218();
        case 219:
            return api.fn_219();
        case 220:
            return api.fn_220();
        case 221:
            return api.fn_221();
        case 222:
            return api.fn_222(a[0]);
        case 223:
            return api.resume_conversation();
        case 224:
            return api.fn_224(a[0], a[1]);
        case 225:
            return api.fn_225(a[0], a[1]);
        case 226:
            return api.fn_226(a[0], a[1], a[2]);
        case 227:
            return api.chars_face_opposite(a[0], a[1]);
        case 228:
            return api.fn_228(a, argc);
        case 229:
            return api.toggle_or_use_char_item(a[0], a[1]);
        case 230:
            return api.fn_230(a[0], a[1], a[2], a[3]);
        case 231:
            return api.fn_231(a[0], a[1]);
        case 232:
            return api.play_tele_effect_at_pos(a[0], a[1]);
        case 233:
            return api.fn_233(a, argc);
        case 234:
            return api.fn_234(a[0]);
        case 235:
            return api.fn_235(a, argc);
        case 236:
            return api.fn_236(a[0], a[1], a[2], a[3]);
        case 237:
            return api.fn_237(a[0]);
        case 238:
            return api.fn_238(a[0]);
        case 239:
            return api.fn_239(a, argc);
        case 240:
            return api.fn_240(a[0], a[1], a[2], a[3]);
        case 241:
            return api.fn_241(a[0], a[1]);
        case 242:
            return api.fn_242(a, argc);
        case 243:
            return api.fn_243(a[0]);
        case 244:
            return api.play_3d_fx(a[0], a[1], a[2], a[3]);
        case 245:
            return api.fn_245(a[0]);
        case 246:
            return api.apply_effect_on_char(a[0], a[1], a[2], a[3]);
        case 247:
            return api.fn_247(a[0], a[1]);
        case 248:
            return api.fn_248(a[0], a[1]);
        case 249:
            return api.fn_249(a[0], a[1]);
        case 250:
            return api.fn_250(a[0]);
        case 251:
            return api.fn_251(a[0], a[1]);
        case 252:
            return api.fn_252(a[0]);
        case 253:
            return api.fn_253(a[0], a[1]);
        case 254:
            return api.fn_254(a[0]);
        case 255:
            return api.force_scroll_to_pos(a[0]);
        case 256:
            return api.fn_256(a[0]);
        case 257:
            return api.fn_257(a[0]);
        case 258:
            return api.fn_258(a[0]);
        case 259:
            return api.fn_259(a[0]);
        case 260:
            return api.fn_260(a[0], a[1], a[2]);
        case 261:
            return api.fn_261(a, argc);
        case 262:
            return api.fn_262(a[0], a[1], a[2], a[3]);
        case 263:
            return api.play_char_ai_script(a[0], a[1]);
        case 264:
            return api.fn_264(a[0]);
        case 265:
            return api.fn_265(a[0], a[1]);
        case 266:
            return api.set_char_lvl(a[0], a[1]);
        case 267:
            return api.char_teleport_to_pos(a[0], a[1], a[2]);
        case 268:
            return api.fn_268(a[0], a[1]);
        case 269:
            return api.load_dialog_by_number(a[0], a[1], a[2]);
        case 270:
            return api.fn_270();
        case 271:
            return api.fn_271(a[0], a[1]);
        case 272:
            return api.fn_272(a[0]);
        case 273:
            return api.set_input_system(a[0]);
        case 274:
            return api.fn_274(a[0], a[1]);
        case 275:
            return api.fn_275(a[0], a[1]);
        case 276:
            return api.fn_276(a[0]);
        case 277:
            return api.fn_277(a[0], a[1]);
        case 278:
            return api.fn_278(a[0], a[1], a[2]);
        case 279:
            return api.set_scene_overwrite_act(a[0], a[1], a[2]);
        case 280:
            return api.fn_280(a[0], a[1], a[2]);
        case 281:
            return api.fn_281(a[0], a[1]);
        case 282:
            return api.fn_282(a[0], a[1]);
        case 283:
            return api.fn_283(a, argc);
        case 284:
            return api.set_sound_volume(a[0], a[1]);
        case 285:
            return api.fn_285();
        case 286:
            return api.remove_effect(a[0]);
        case 287:
            return api.set_input_sys_2_if_pos_occupied(a[0], a[1]);
        case 288:
            return api.fn_288(a[0], a[1]);
        case 289:
            return api.fn_289(a, argc);
        case 290:
            return api.fn_290(a[0]);
        case 291:
            return api.fn_291(a[0]);
        case 292:
            return api.fn_292();
        case 293:
            return api.stop_playing_sound(a[0]);
        case 294:
            return api.fn_294(a[0]);
        case 295:
            return api.fn_295(a[0]);
        case 296:
            return api.fn_296(a[0], a[1]);
        case 297:
            return api.is_local_timer_greater_than(a[0]);
        case 298:
            return api.is_local_timer_between(a[0], a[1]);
        case 299:
            return api.fn_299(a[0], a[1]);
        case 300:
            return api.play_char_anim(a[0], a[1], a[2]);
        case 301:
            return api.fn_301(a[0]);
        case 302:
            return api.open_save_screen(a[0]);
        case 303:
            return api.fn_303(a[0]);
        case 304:
            return api.char_unfollow_char(a[0]);
        case 305:
            return api.char_follow_char(a[0], a[1]);
        case 306:
            return api.fn_306(a[0], a[1]);
        case 307:
            return api.fn_307(a[0]);
        case 308:
            return api.fn_308();
        case 309:
            return api.fn_309(a, argc);
        case 310:
            return api.fn_310(a, argc);
        case 311:
            return api.fn_311(a, argc);
        case 312:
            return api.fn_312(a, argc);
        default:
            return api.unhandled(function, a, argc);
    }
}

}  // namespace silver
