// Skriptfunktionen der Handlung (docs/module-handlung.md, Nummern und Argumente nach docs/funktionen.tsv): Raumwechsel
// 230 und 193, Raumzustand anderer Räume 130 und 280, Türmerker 113, Eingangstür 111, Raumgedächtnis anderer Räume
// 77, 124, 191, 192, Filme 203 und 204, Spielende 38, Weltkarte 11 und 248. Die Namen in engine/script sind noch die
// alten (fn_230 usw.); die vorgeschlagenen Namen stehen am Ende jeder Deklaration in game/game_api_impl.h.
#include <array>

#include "core/log.h"
#include "game/animation_set.h"
#include "game/char_history.h"
#include "game/game_api_impl.h"
#include "game/game_session.h"
#include "game/story.h"
#include "script/vm.h"

namespace silver::game {

namespace {
// Raumfelder (scene_info_p, Versatz in Byte), docs/module-funktionen.md "Raumsatz in levels.sct".
constexpr uint32_t kRoomVariant = 4;  // Wort 1: PAK-Variante
}  // namespace

std::string GameApiImpl::room_key(int32_t zone, int32_t room) const {
    return lower_ascii(str(zone)) + "/" + lower_ascii(str(room));
}

// 230 change_scene(gebiet, raum, &lage, zielzustand), belegt: die Gruppe wechselt an eine feste Lage im Zielraum und
// der Zielraum bekommt den Zustand (alle 44 Zielzustände fragt das Zielskript ab). Ankunft ohne Tür (111 = -1).
int32_t GameApiImpl::fn_230(int32_t zone, int32_t room, int32_t pos_ptr, int32_t state) {
    handled(230);
    SceneChange c;
    c.room = room_key(zone, room);
    c.has_pos = resolve_pos(pos_ptr, c.pos);
    c.set_state = true;
    c.state = state;
    c.why = "230 change_scene aus " + (s_.room_ ? s_.room_->name : std::string("?"));
    s_.story().change_scene(c);
    return 0;
}

// 130 get_room_state(gebiet, raum), vermutet: room_state eines anderen Raums (Gegenstück zu 278).
int32_t GameApiImpl::fn_130(int32_t zone, int32_t room) {
    handled(130);
    return vm().vars().scene_field(room_key(zone, room), GameVars::kRoomState);
}

// 280 set_room_variant(gebiet, raum, n), belegt: Raumfeld +4 eines anderen Raums; wirkt beim nächsten Betreten
// (GameSession::enter_room lädt rep<n>.pak). Wie bei den Zuweisungen der Räume an ihr eigenes Feld +4 (dockside
// on_exit: "*scene_info_p+1 = 1") wird der laufende Raum nicht neu geladen.
int32_t GameApiImpl::fn_280(int32_t zone, int32_t room, int32_t variant) {
    handled(280);
    const std::string key = room_key(zone, room);
    vm().vars().set_scene_field(key, kRoomVariant, variant);
    log_line("Raumvariante %s = %d", key.c_str(), variant);
    return 0;
}

// 193 send_char_to_scene(figur, gebiet, raum, n), vermutet (game/story.h).
int32_t GameApiImpl::fn_193(int32_t char_ptr, int32_t zone, int32_t room, int32_t arrival) {
    handled(193);
    s_.story().send_char(char_ptr, room_key(zone, room), arrival);
    return 0;
}

// 113 set_door_flags_in_scene(gebiet, raum, ausgang, merker), belegt (0x500390): überschreibt das Türfeld des Raums
// (game/doors.cpp). gno/screen6 beim Umbau von Gno, rain/wiztower für to_dock.
int32_t GameApiImpl::fn_113(int32_t zone, int32_t room, int32_t exit, int32_t flags) {
    handled(113);
    const std::string key = room_key(zone, room);
    if (exit >= 0 && exit < GameVars::kDoorCount) s_.vars().set_scene_field(key, GameVars::door_field(exit), flags);
    log_line("Türmerker %s Ausgang %d = %d", key.c_str(), exit, flags);
    return 0;
}

// 111 get_entry_door(), belegt: Ausgang, durch den die Gruppe hereinkam; -1 ohne Tür (230, Karte).
int32_t GameApiImpl::fn_111() {
    handled(111);
    return s_.story().entry_door();
}

// Raumgedächtnis: Satz {id, a, b, c} (exbarrac schreibt VAR_59 = 333, VAR_60 = index, ... und liest nach
// load_pos_from_room_memory(333, &VAR_59) VAR_60; veranda liest nach 216(0, &VAR_40) die Lage aus VAR_41 bis 43).
// 77 save_room_memory_in(id, &satz, gebiet, raum): Satz in einen anderen Raum schreiben.
int32_t GameApiImpl::fn_77(int32_t id, int32_t record, int32_t zone, int32_t room) {
    handled(77);
    if (!vm().is_data_address(record)) return 0;
    std::array<int32_t, 3> v = {vm().read_word(record, 1), vm().read_word(record, 2), vm().read_word(record, 3)};
    s_.room_memory_[std::make_pair(room_key(zone, room), id)] = v;
    return 0;
}

// 124 load_room_memory_from(id, &satz, gebiet, raum): Satz eines anderen Raums lesen (1 = gefunden).
int32_t GameApiImpl::fn_124(int32_t id, int32_t record, int32_t zone, int32_t room) {
    handled(124);
    auto it = s_.room_memory_.find(std::make_pair(room_key(zone, room), id));
    if (it == s_.room_memory_.end() || !vm().is_data_address(record)) return 0;
    vm().write_word(record, 0, id);
    for (int i = 0; i < 3; ++i) vm().write_word(record, i + 1, it->second[size_t(i)]);
    return 1;
}

// 191 has_room_memory(id, CURRENT_LEVEL, CURRENT_SCENE) und 192 has_room_memory_in(id, gebiet, raum).
int32_t GameApiImpl::fn_191(int32_t id, int32_t zone, int32_t room) {
    handled(191);
    return s_.room_memory_.count(std::make_pair(room_key(zone, room), id)) ? 1 : 0;
}

int32_t GameApiImpl::fn_192(int32_t id, int32_t zone, int32_t room) {
    handled(192);
    return s_.room_memory_.count(std::make_pair(room_key(zone, room), id)) ? 1 : 0;
}

// 203 play_movie("BOAT2"), belegt: Smacker-Film aus silver/intro. 204 play_avi("OUT2.AVI"), belegt.
int32_t GameApiImpl::fn_203(int32_t name) {
    handled(203);
    s_.story().play_movie("intro/" + lower_ascii(str(name)) + ".smk");
    return 0;
}

int32_t GameApiImpl::fn_204(int32_t name) {
    handled(204);
    s_.story().play_movie("intro/" + lower_ascii(str(name)));
    return 0;
}

// 38 end_game(), vermutet: einziger Aufruf in outro/e_onship nach OUTCOMP.AVI.
int32_t GameApiImpl::fn_38() {
    handled(38);
    s_.story().end_game();
    return 0;
}

// 11 show_map(), vermutet: einziger Aufruf in haven/h_orout, nachdem der Herzog die Karte (Gegenstand 107)
// übergeben hat. Schaltet die Karte frei und bittet die Ansicht, sie zu öffnen.
int32_t GameApiImpl::fn_11() {
    handled(11);
    s_.story().show_map();
    return 0;
}

// 248 show_item_received(gegenstand, dauer), vermutet: mit 107 (map, silver-sct items.md) gilt die Karte als
// erhalten. Die Anzeige selbst gehört den Gegenständen (ItemSink, sonst Platzhalter).
int32_t GameApiImpl::fn_248(int32_t item_type, int32_t duration) {
    if (item_type == 107) s_.story().give_map();
    const int32_t a[] = {item_type, duration};
    return item(248, a, 2);
}

// 302 open_save_screen(zustand), belegt an der Exe (0x4eaaa0): merkt das Argument und wechselt in den Zustand 8
// (Speichern). Das Argument ist der room_state, den der Speicherschreiber (0x500df0) nur für die Dauer des Schreibens
// in den laufenden Raum setzt (41 Aufrufe mit 20, 6 mit 2, 2 mit 4). Vermutet: das Original betritt den Raum
// beim Laden neu. Unsere Stände halten den laufenden Zustand samt Skriptdaten, darum bleibt das Argument unbenutzt.
int32_t GameApiImpl::open_save_screen(int32_t) {
    handled(302);
    s_.story().open_save_screen();
    return 0;
}

// 51, 68, 221, belegt an der Exe (0x4cc9e0 legt die Figur mit Gebiet und Raum -1 ab, 0x4cca20 leert die Liste,
// 0x4cd4f0 erzeugt die Einträge mit -1 neu): palace/s_throne stellt die Gefährten vor dem Endkampf zurück,
// outro/e_throne holt sie wieder.
int32_t GameApiImpl::create_char_game_history_link(int32_t char_ptr) {
    handled(51);
    if (const Actor* a = actor(char_ptr)) {
        s_.story().keep_char(a->id);
        s_.history_->keep_hero(*a);
    }
    return 0;
}

int32_t GameApiImpl::fn_52(int32_t char_ptr) {  // char_stay_behind
    handled(52);
    if (const Actor* a = actor(char_ptr)) s_.history_->stay_behind(*a);
    return 0;
}

int32_t GameApiImpl::fn_68() {
    handled(68);
    s_.story().take_kept_chars();
    return 0;
}

int32_t GameApiImpl::fn_221() {
    handled(221);
    for (const std::string& id : s_.story().take_kept_chars())
        if (Actor* a = s_.find(s_.add_hero(id))) s_.history_->restore_hero(*a);
    return 0;
}

}  // namespace silver::game
