#include "game/game_api_impl.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "assets/game_data.h"
#include "core/file.h"
#include "core/log.h"
#include "game/camp.h"
#include "game/char_history.h"
#include "game/char_script.h"
#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/generators.h"
#include "game/magic.h"
#include "script/vm.h"
#include "video/room_anim.h"
#include "video/smacker.h"

namespace silver::game {

namespace {

float dist_xz(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

float yaw_to(const Vec3& from, const Vec3& to, float fallback) {
    const float dx = to.x - from.x, dz = to.z - from.z;
    if (std::fabs(dx) < 0.01f && std::fabs(dz) < 0.01f) return fallback;
    return std::atan2(dx, dz) * 180.0f / 3.14159265358979f;
}

int32_t round_i(float v) {
    return int32_t(std::lround(v));
}

}  // namespace

void GameApiImpl::reset() {
    anims_.clear();
    next_sound_ = 1;
    next_room_anim_ = 1;
}

Actor* GameApiImpl::actor(int32_t char_ptr) const {
    return s_.find(char_ptr);
}

void GameApiImpl::handled(uint32_t function) {
    ++s_.handled_[function];
}

int32_t GameApiImpl::placeholder(uint32_t function, const int32_t* args, size_t argc) {
    ++s_.placeholder_[function];
    return NullApi::unhandled(function, args, argc);
}

std::string GameApiImpl::str(int32_t ptr) const {
    return vm().read_string(ptr);
}

bool GameApiImpl::resolve_pos(int32_t ptr, Vec3& out) const {
    if (ptr >= kPosBase && ptr < kPosBase + 0x01000000) {
        const Actor* a = s_.actor(kActorBase + (ptr - kPosBase));
        if (!a) return false;
        out = a->position;
        return true;
    }
    if (!vm().is_data_address(ptr)) return false;
    out = {float(vm().read_word(ptr, 0)), float(vm().read_word(ptr, 1)), float(vm().read_word(ptr, 2))};
    return true;
}

// ---------------------------------------------------------------------------------------------------------
// Figuren

// create_char(Lage, Kennung, Richtung, Anfangszustand), 147. Kennung "HDAVID" holt David aus der Gruppe (davhouse
// act1 legt ihn so an; in den übrigen Räumen holen die Skripte ihn mit get_char_handle(65536)). Weitere Kennungen
// mit h und ohne Punkt am Ende ("hsekune") kommen in die Gruppe (silver-sct characters.md: h = spielbar, h...'.' =
// Freund, nicht spielbar; vermutet). Richtung: Gradzahl wie in RoomScene (Nullrichtung und Drehsinn offen,
// docs/module-szene.md). Der Anfangszustand (13 meist, 14 Truhen, 15 offene Truhe, 16 Fledermäuse, 17 Mimiks) wird nur
// bei Figuren mit Vorsilbe b gemerkt (object_p+20, game/items_system.h).
int32_t GameApiImpl::create_char(int32_t pos_ptr, int32_t char_string_id, int32_t face, int32_t init_state) {
    handled(147);
    Vec3 pos;
    const bool has_pos = resolve_pos(pos_ptr, pos);
    return spawn_char(str(char_string_id), pos, has_pos, face, init_state);
}

// 161 (Exe 0x50d940): dieselbe Anlage wie create_char (0x49f270 ruft sie), Lage, Richtung und Zustand stehen schon in
// der Vorgabe. Einziger Nutzer gno/gnolast ("ntyronis", "btreasure"). silver-sct druckt die großen Zahlen dort
// gekürzt; die Datei hat 16.16-Werte (Truhe 1411 21 4459).
int32_t GameApiImpl::fn_161(int32_t name_ptr) {
    handled(161);
    const auto preset = [this](uint32_t offset) { return s_.vars_.object_field(0, GameVars::kCreatePreset, offset); };
    const Vec3 pos{float(preset(16)) / 65536, float(preset(20)) / 65536, float(preset(24)) / 65536};
    return spawn_char(str(name_ptr), pos, true, preset(28), preset(0));
}

// 146 create_char_through_door(Tür, Figur, Richtung, Zustand), Exe 0x49f1f0: wie 147 an Punkt B des Türsatzes
// (dorthin geht auch 43). winter/palace33 holt so Frink in den Thronsaal und wartet danach auf ihn.
int32_t GameApiImpl::fn_146(int32_t a0, int32_t a1, int32_t a2, int32_t a3) {
    handled(146);
    const RoomExit* e = s_.room_ ? s_.room_->exit(a0) : nullptr;
    return spawn_char(str(a1), e ? e->beyond : Vec3(), e != nullptr, a2, a3);
}

// 153(Art, Satz): Teleportfelder (Exe 0x50c950). Art 1: {&a, Radius, &b} in beide Richtungen, Art 0: {&Feld, Radius,
// Anzahl, &Ziele} reihum.
int32_t GameApiImpl::fn_153(int32_t a0, int32_t a1) {
    handled(153);
    const auto word = [&](int i) { return vm().read_word(a1, i); };
    HeroTeleport t;
    Vec3 p;
    if (!vm().is_data_address(a1) || !resolve_pos(word(0), t.pad)) return 0;
    t.radius = float(word(1));
    if (a0 == 1) {
        if (!resolve_pos(word(2), p)) return 0;
        s_.teleports_.push_back({p, t.radius, {t.pad}, 0});
        t.targets = {p};
    } else {
        for (int32_t i = 0; i < word(2) && i < 16; ++i)
            if (resolve_pos(word(3) + 12 * i, p)) t.targets.push_back(p);
    }
    s_.teleports_.push_back(t);
    return 0;
}

int32_t GameApiImpl::spawn_char(std::string id, Vec3 pos, bool has_pos, int32_t face, int32_t init_state) {
    if (id.empty()) id = "unbekannt";
    if ((id[0] == 'i' || id[0] == 'I') && has_pos) {
        // Vorsilbe i = Gegenstand am Boden (davinner "iapple"): die Gegenstandssenke legt ihn hin, aufheben per Klick.
        Vec3 g;
        Vec3 p = pos;
        if (s_.room_ && s_.room_->mesh.ground(p, g) && std::fabs(g.y - p.y) < 300) p = g;
        const int32_t uid = s_.sinks_.items->spawn_ground_item(s_, id.substr(1), p);
        if (uid != 0) return uid > 0 ? uid : 0;
    }
    Actor* a = nullptr;
    const bool is_david = s_.chars_.folder_for(id) == "david";
    if (is_david && s_.david_) {
        a = s_.find(s_.david_);
    }
    if (!a) {
        a = &s_.create_actor(id, pos, float(face));
        // Vorsilbe f = Liste der Gegner (0x48a4e0), auch ohne Gegnertyp (gno/screen6 "fdemonb"): sie zählen für
        // get_num_of_enemies (0x506700: alle Figuren ohne die Listen h, n und b).
        if (a->prefix('f')) a->enemy = true;
        // Figurnummer: eine Ziffer am Ende zählt dazu (belegt, 0x4ca1e0): die Skripte fragen "btreasure9" als
        // 0x170009 ab.
        if (a->set && a->set->char_handle > 0 && id.back() >= '0' && id.back() <= '9') a->handle_id += id.back() - '0';
        if (lower_ascii(id)[0] == 'b')
            s_.vars_.set_object_field(a->handle, GameVars::kObject, GameVars::kObjectState, init_state);
        if (is_david && !s_.david_) {
            // Neues Spiel nach dem Vorspiel (verdante/dockside ohne David, game/story.h): davhouse act1 legt David an,
            // er wird David und primärer Held.
            a->hero = true;
            s_.david_ = a->handle;
            s_.party_.insert(s_.party_.begin(), PartyMember{a->handle, true});
            s_.primary_ = 0;
        } else {
            join_if_hero(*a, id);
        }
    }
    if (has_pos) {
        Vec3 g;
        if (s_.room_ && s_.room_->mesh.ground(pos, g) && std::fabs(g.y - pos.y) < 300) pos = g;
        a->position = pos;
    }
    a->yaw = float(face);
    a->path.clear();
    a->path_index = 0;
    a->pending_exit = -1;
    if (a->prefix('b')) s_.history_->replaced(*a);
    take_global_inventory(*a);
    return a->handle;
}

// create_char (Exe 0x48a4e0) gibt der neuen Figur über 0x48d350 die Liste global_inventory_p: Paare {Gegenstand,
// Menge << 16 | Merker} bis -1, wie add_item_to_char; danach ist die Variable leer. So füllen die Raumskripte ihre
// Truhen (davinner: Kurzschwert und Holzschild). Paare mit Merker 0x20 gibt die Exe nur unter einer Bedingung
// (DAT_006e5140, Bedeutung offen), hier nie.
void GameApiImpl::take_global_inventory(const Actor& a) {
    const int32_t list = s_.vars_.global(GameVars::kGlobalInventory);
    s_.vars_.set_global(GameVars::kGlobalInventory, 0);
    if (a.hero || !list || !vm().is_data_address(list)) return;
    for (int i = 0; i < 64; i += 2) {
        const int32_t args[4] = {a.handle, vm().read_word(list, i), vm().read_word(list, i + 1), 0};
        if (args[1] < 0) break;
        int32_t uid = 0;
        if (!(args[2] & 0x20)) s_.sinks_.items->item_call(s_, *this, 6, args, 4, uid);
    }
}

int32_t GameApiImpl::char_walk_to(int32_t char_ptr, int32_t x, int32_t y, int32_t z) {
    handled(24);
    Actor* a = actor(char_ptr);
    if (!a) return 0;
    a->pending_exit = -1;
    if (!s_.walk_to(*a, {float(x), float(y), float(z)})) log_line("char_walk_to: kein Weg für %s", a->id.c_str());
    return 0;
}

int32_t GameApiImpl::char_walk_to_pos(int32_t char_ptr, int32_t position_ptr) {
    handled(26);
    Actor* a = actor(char_ptr);
    Vec3 p;
    if (!a || !resolve_pos(position_ptr, p)) return 0;
    a->pending_exit = -1;
    s_.walk_to(*a, p);
    return 0;
}

int32_t GameApiImpl::set_char_running(int32_t char_ptr) {
    handled(32);
    if (Actor* a = actor(char_ptr)) a->running = true;
    return 0;
}

int32_t GameApiImpl::set_char_walking(int32_t char_ptr) {
    handled(34);
    if (Actor* a = actor(char_ptr)) a->running = false;
    return 0;
}

// 35: zu einer anderen Figur gehen und im Abstand `radius` stehen bleiben (vermutet nach dem Namen).
int32_t GameApiImpl::char_approach_char_pos(int32_t src_char_ptr, int32_t dest_char_ptr, int32_t radius) {
    handled(35);
    Actor* a = actor(src_char_ptr);
    const Actor* b = actor(dest_char_ptr);
    if (!a || !b) return 0;
    const float d = dist_xz(a->position, b->position);
    Vec3 target = b->position;
    if (d > 1) {
        const float k = std::max(0.0f, d - float(radius)) / d;
        target = a->position + (b->position - a->position) * k;
    }
    s_.walk_to(*a, target);
    return 0;
}

// 37: steht die Figur (kein Weg, keine Einmal-Animation)? Unbekannte Figuren gelten als stehend (wie NullApi).
int32_t GameApiImpl::is_char_standing(int32_t char_ptr) {
    handled(37);
    const Actor* a = actor(char_ptr);
    if (!a) return 1;
    return !a->moving() && !a->one_shot ? 1 : 0;
}

int32_t GameApiImpl::fn_258(int32_t door) {
    handled(258);
    s_.camp().send(door);
    return 0;
}

int32_t GameApiImpl::char_turn_to_pos(int32_t char_ptr, int32_t pos_ptr) {
    handled(53);
    Actor* a = actor(char_ptr);
    Vec3 p;
    if (a && resolve_pos(pos_ptr, p)) a->yaw = yaw_to(a->position, p, a->yaw);
    return 0;
}

// Wegpunkte (8, 16, 63): create_waypoint legt einen Punkt in eine Liste des Raums (Rückgabe wird in den Skripten
// nie benutzt), add_waypoint_to_char gibt der Figur den Punkt mit diesem Index (courtyrd: 0 bis 3 nach vier
// create_waypoint), clear_char_waypoints leert die Liste. Die Figur geht die Punkte reihum ab (vermutet: Streife).
int32_t GameApiImpl::create_waypoint(int32_t x, int32_t y, int32_t z) {
    handled(8);
    s_.waypoints_.push_back({float(x), float(y), float(z)});
    return int32_t(s_.waypoints_.size() - 1);
}

int32_t GameApiImpl::add_waypoint_to_char(int32_t char_ptr, int32_t waypoint) {
    handled(16);
    if (Actor* a = actor(char_ptr)) a->waypoints.push_back(waypoint);
    return 0;
}

int32_t GameApiImpl::clear_char_waypoints() {
    handled(63);
    s_.waypoints_.clear();
    return 0;
}

int32_t GameApiImpl::char_stop(int32_t char_ptr) {
    handled(95);
    if (Actor* a = actor(char_ptr)) {
        a->path.clear();
        a->path_index = 0;
        a->pending_exit = -1;
    }
    return 0;
}

int32_t GameApiImpl::get_char_handle_id(int32_t char_ptr) {
    handled(102);
    const Actor* a = actor(char_ptr);
    return a ? a->handle_id : 0;
}

// 103: Lage einer Figur als "Zeiger"; die Skripte geben ihn nur an andere Funktionen weiter
// (char_turn_to_pos(x, get_char_pos(y)), silver-sct func_refs/103.md).
int32_t GameApiImpl::get_char_pos(int32_t char_ptr) {
    handled(103);
    return actor(char_ptr) ? kPosBase + (char_ptr - kActorBase) : 0;
}

// 106 (Exe 0x49e6a0): Zeiger auf die Lage der Figur, also wie 103 (Möwenschreie, Kamerafahrt 288).
int32_t GameApiImpl::get_char_movement_ptr(int32_t char_ptr) {
    handled(106);
    return actor(char_ptr) ? kPosBase + (char_ptr - kActorBase) : 0;
}

int32_t GameApiImpl::get_char_handle(int32_t char_handle_id) {
    handled(105);
    for (const auto& kv : s_.actors_)
        if (kv.second.handle_id == char_handle_id && !kv.second.dead) return kv.first;  // Tote zählen nicht
    return 0;
}

// 22: belegt liefert es die Figur (chains/room3 setzt script_object auf die Rückgabe, winter/palace33 Skript 8 nimmt
// sie als DAVID), nicht nur 0/1 (docs/funktionen.tsv).
int32_t GameApiImpl::is_char_handle_in_level(int32_t char_handle_id) {
    handled(22);
    for (const auto& kv : s_.actors_)
        if (kv.second.handle_id == char_handle_id) return kv.first;
    return 0;
}

// 112 get_david_char beginnt die Aufzählung der Gruppe (erster Held, David), 126 get_next_char_from_list liefert den
// nächsten Helden, am Ende 0 (belegt: while(david) { ...; david = get_next_char_from_list() } in lmetalon/black_in,
// palace/s_room_2, outro/e_onship SCRIPT_7 ordnet so VAR_0 David, VAR_1 und VAR_2 den Gefährten zu).
int32_t GameApiImpl::get_david_char() {
    handled(112);
    list_pos_ = 0;
    list_given_ = 0;
    return s_.party_.empty() ? s_.david_ : s_.party_[0].handle;
}

int32_t GameApiImpl::get_next_char_from_list() {
    handled(126);
    // Die Raumskripte legen die Gruppe in Felder mit drei Plätzen (93 Skripte zählen sie auf): mehr bekommen sie nie,
    // ein vierter Held überschriebe ihre Variablen (belegt: chains/cells, die Thronsaalszene blieb stehen). Bei einer
    // größeren Gruppe fallen Gefallene heraus, sonst schickt die Szene einen Toten los (outro/e_cori_1).
    while (++list_pos_ < s_.party_.size() && list_given_ < 2) {
        const int32_t h = s_.party_[list_pos_].handle;
        const Actor* a = actor(h);
        if (s_.party_.size() > 3 && (!a || a->dead)) continue;
        ++list_given_;
        return h;
    }
    return 0;
}

int32_t GameApiImpl::get_selected_hero() {
    handled(114);
    const Actor* p = s_.primary_actor();
    return p ? p->handle : 0;
}

int32_t GameApiImpl::get_char_x(int32_t char_ptr) {
    handled(119);
    const Actor* a = actor(char_ptr);
    return a ? round_i(a->position.x) : 0;
}

int32_t GameApiImpl::get_char_y(int32_t char_ptr) {
    handled(120);
    const Actor* a = actor(char_ptr);
    return a ? round_i(a->position.y) : 0;
}

int32_t GameApiImpl::get_char_z(int32_t char_ptr) {
    handled(121);
    const Actor* a = actor(char_ptr);
    return a ? round_i(a->position.z) : 0;
}

int32_t GameApiImpl::is_char_at_pos(int32_t char_ptr, int32_t pos_ptr, int32_t radius) {
    handled(168);
    const Actor* a = actor(char_ptr);
    Vec3 p;
    if (!a || !resolve_pos(pos_ptr, p)) return 0;
    return dist_xz(a->position, p) <= float(std::max(radius, 1)) ? 1 : 0;
}

// 170 (Exe 0x48f690): object_p+28 Bit 22, die Truhe ist unsichtbar und nicht anklickbar, bis ein Held den Ring der
// Sicht trägt (game/items_system.cpp). Alle 40 Aufrufe gelten btreasure9.
int32_t GameApiImpl::fn_170(int32_t char_ptr) {
    handled(170);
    if (!actor(char_ptr)) return 0;
    GameVars& v = s_.vars_;
    v.set_object_field(char_ptr, GameVars::kObject, GameVars::kObjectMarks,
                       v.object_field(char_ptr, GameVars::kObject, GameVars::kObjectMarks) | GameVars::kObjectHidden);
    return 0;
}

// 141 set_char_identity (Exe 0x50e800): die Figur bekommt Aussehen und Animationen einer anderen Figurenart, Werte
// und Nummer bleiben (palace: David als nemdave, 65536 macht es rückgängig). Hier nur das Modell: nemdave nutzt
// dieselben allgemeinen Animationen wie David.
int32_t GameApiImpl::fn_141(int32_t char_ptr, int32_t handle_kind) {
    handled(141);
    const Actor* a = actor(char_ptr);
    if (a)
        s_.vars_.set_object_field(char_ptr, GameVars::kObject, GameVars::kObjectLook,
                                  handle_kind == a->handle_id ? 0 : handle_kind);
    return 0;
}

// 142 (Exe 0x4f39a0 "remove_item_from_char_pie" über das ganze Inventar der Gruppe): alles weg, palace/s_throne gibt
// David danach Schwert und Schild von Nemesis-David.
int32_t GameApiImpl::fn_142() {
    return item(142, nullptr, 0);
}

// 207 (Exe 0x4a14d0): für jeden Gegner (Vorsilbe f) Prüfung(Gegner, Wert), bei wahr Handlung(Gegner, Lage); beides
// sind Verweise auf Skriptfunktionen. Das Spiel nutzt nur haven/havenadd mit 169 (Exe 0x49f900: x kleiner Wert) und
// 179 (0x49fa90: Blitz von der Lage zur Figur, 50 Takte, Ton 139, Figur weg): das Tor der Rebellen erschlägt
// Verfolger.
int32_t GameApiImpl::fn_207(int32_t predicate, int32_t action, int32_t value, int32_t position_ptr) {
    if (predicate != ScriptVm::kFuncRefBase + 169 || action != ScriptVm::kFuncRefBase + 179) {
        const int32_t args[4] = {predicate, action, value, position_ptr};
        return unhandled(207, args, 4);
    }
    handled(207);
    Vec3 from;
    const bool has_pos = resolve_pos(position_ptr, from);
    for (auto& kv : s_.actors_) {
        Actor& a = kv.second;
        if (!a.prefix('f') || a.gone || a.position.x >= float(value)) continue;
        a.gone = true;
        s_.magic_->play_3d_fx("BOLT", {has_pos ? from : a.position, a.position + Vec3{0, kCastHeight, 0}}, Vec3(), 50);
        s_.sinks_.audio->play_sound(0, 0, 139, false, has_pos, from);
    }
    return 0;
}

// 209 (Exe 0x478630): 1, wenn ein Geschoss jenseits der Schwelle ist (wie 138, für die Liste der Geschosse);
// palace/s_throne lässt Silver so ausweichen.
int32_t GameApiImpl::fn_209(int32_t line_ptr) {
    handled(209);
    for (const Projectile& p : s_.magic_->projectiles())
        if (past_line(line_ptr, p.pos)) return 1;
    if (const CombatSystem* c = s_.combat())
        for (const Shot& p : c->shots())
            if (past_line(line_ptr, p.pos)) return 1;
    return 0;
}

// 178: Figur aus dem Raum nehmen. Helden der Gruppe bleiben (eigene Wahl: sonst verschwände David).
int32_t GameApiImpl::remove_char(int32_t char_ptr) {
    handled(178);
    Actor* a = actor(char_ptr);
    if (!a || a->handle == s_.david_) return 0;
    if (a->hero) {
        // Auch Gefährten (Exe 0x49fa40 ohne Ausnahme; palace/s_throne entfernt sie nach 51, haven/h_campbt Sekune).
        s_.leave_party(a->handle);
        a->hero = false;
    }
    a->gone = true;
    return 0;
}

void GameApiImpl::join_if_hero(Actor& a, const std::string& id) {
    const std::string l = lower_ascii(id);
    if (l.empty() || l[0] != 'h' || l.back() == '.' || s_.party_.size() >= s_.party_limit_) return;
    a.hero = true;
    a.enemy = false;
    s_.party_.push_back({a.handle, false});
}

int32_t GameApiImpl::load_anim(int32_t anim_name_ptr) {
    handled(183);
    anims_.push_back(lower_ascii(str(anim_name_ptr)));
    return kAnimBase + int32_t(anims_.size() - 1);
}

// 187: Tabelle wie override_movement_anims_table (je Eintrag 6 Wörter: Name, Ereignis, ...); Ereignis 0 ersetzt
// die Stehanimation (davhouse: {"stdstill", 0, 0, 5, 0, 0} für HDAVID).
int32_t GameApiImpl::load_char_anim(int32_t char_ptr, int32_t anim_table) {
    handled(187);
    Actor* a = actor(char_ptr);
    if (!a || !vm().is_data_address(anim_table)) return 0;
    for (int i = 0; i < 64; ++i) {
        const int32_t name = vm().read_word(anim_table, i * 6);
        if (name == 0 || !vm().is_data_address(name)) break;
        const int32_t event = vm().read_word(anim_table, i * 6 + 1);
        if (event != 0) continue;
        if (const AnimInfo* info = s_.chars_.anim(a->set ? a->set->folder : std::string(), str(name))) {
            a->stand_anim = info->path;
            a->stand_frames = info->frames;
        }
    }
    return 0;
}

// 198: gerade Linie ohne Laufnetz (Flugwege in verdante/dockside liegen 1.000 bis 2.100 über dem Boden,
// docs/module-navigation.md).
int32_t GameApiImpl::fly_to_pos(int32_t char_ptr, int32_t is_run, int32_t pos_ptr) {
    handled(198);
    Actor* a = actor(char_ptr);
    Vec3 p;
    if (!a || !resolve_pos(pos_ptr, p)) return 0;
    a->running = is_run != 0;
    s_.walk_to(*a, p, true);
    return 0;
}

int32_t GameApiImpl::chars_face_opposite(int32_t char1_ptr, int32_t char2_ptr) {
    handled(227);
    Actor* a = actor(char1_ptr);
    Actor* b = actor(char2_ptr);
    if (!a || !b) return 0;
    a->yaw = yaw_to(a->position, b->position, a->yaw);
    b->yaw = yaw_to(b->position, a->position, b->yaw);
    return 0;
}

int32_t GameApiImpl::char_teleport_to_pos(int32_t char_ptr, int32_t position_ptr, int32_t /*unknown*/) {
    handled(267);
    Actor* a = actor(char_ptr);
    Vec3 p;
    if (!a || !resolve_pos(position_ptr, p)) return 0;
    Vec3 g;
    if (s_.room_ && s_.room_->mesh.ground(p, g) && std::fabs(g.y - p.y) < 300) p = g;
    a->position = p;
    a->path.clear();
    a->path_index = 0;
    return 0;
}

// 300: Einmal-Animation aus load_anim; danach steht die Figur wieder (is_char_standing wartet darauf, vermutet).
int32_t GameApiImpl::play_char_anim(int32_t char_ptr, int32_t anim_name_ptr, int32_t /*unknown*/) {
    handled(300);
    Actor* a = actor(char_ptr);
    if (!a) return 0;
    std::string name;
    if (anim_name_ptr >= kAnimBase && anim_name_ptr < kAnimBase + int32_t(anims_.size()))
        name = anims_[size_t(anim_name_ptr - kAnimBase)];
    else if (vm().is_data_address(anim_name_ptr))
        name = str(anim_name_ptr);
    const AnimInfo* info = s_.chars_.anim(a->set ? a->set->folder : std::string(), name);
    if (!info) {
        log_line("play_char_anim: Animation %s für %s fehlt", name.c_str(), a->id.c_str());
        return 0;
    }
    a->path.clear();
    a->path_index = 0;
    s_.set_anim(*a, info->path, info->frames, true);
    a->state = ActorState::Action;
    return 0;
}

int32_t GameApiImpl::char_unfollow_char(int32_t char_ptr) {
    handled(304);
    if (Actor* a = actor(char_ptr)) a->follow = 0;
    return 0;
}

int32_t GameApiImpl::char_follow_char(int32_t char1_ptr, int32_t char2_ptr) {
    handled(305);
    if (Actor* a = actor(char1_ptr)) a->follow = actor(char2_ptr) ? char2_ptr : 0;
    return 0;
}

// 25 (silver-sct func_19)(Figur, Ziel): zum Ziel gehen, vermutet nach davhouse act2: set_char_running(David),
// func_19(David, Großvater), danach wartet das Skript mit is_char_at_pos(David, Lage des Großvaters, 300) auf die
// Ankunft; 18 der 56 Aufrufe gehen zu get_selected_hero(). Die Figur bleibt 120 Einheiten vor dem Ziel stehen
// (eigene Wahl, wie char_approach_char_pos).
int32_t GameApiImpl::fn_25(int32_t a0, int32_t a1) {
    handled(25);
    Actor* a = actor(a0);
    const Actor* b = actor(a1);
    if (!a || !b || a == b) return 0;
    const float d = dist_xz(a->position, b->position);
    Vec3 target = b->position;
    if (d > 1) target = a->position + (b->position - a->position) * (std::max(0.0f, d - 120.0f) / d);
    a->pending_exit = -1;
    s_.walk_to(*a, target);
    return 0;
}

// ---------------------------------------------------------------------------------------------------------
// Raum

// 7 und 216: Lage unter einer Nummer je Raum merken (über Raumbesuche hinweg) und in ein Datenfeld zurückschreiben.
// 7 save_room_memory(id, a, b, c) und 216 load_room_memory(id, &satz): Raumgedächtnis des laufenden Raums. Der Satz
// hat 4 Wörter {id, a, b, c}: exbarrac liest nach 216(333, &VAR_59) den Wert aus VAR_60, veranda nach 216(0, &VAR_40)
// die Lage aus VAR_41 bis VAR_43 (docs/module-handlung.md). Andere Räume: game/story_api.cpp (77, 124, 191, 192).
int32_t GameApiImpl::save_pos_to_room_memory(int32_t id, int32_t x, int32_t y, int32_t z) {
    handled(7);
    if (s_.room_) s_.room_memory_[std::make_pair(s_.room_->name, id)] = {x, y, z};
    return 0;
}

int32_t GameApiImpl::load_pos_from_room_memory(int32_t id, int32_t unpack_memory_location) {
    handled(216);
    if (!s_.room_) return 0;
    auto it = s_.room_memory_.find(std::make_pair(s_.room_->name, id));
    if (it == s_.room_memory_.end() || !vm().is_data_address(unpack_memory_location)) return 0;
    vm().write_word(unpack_memory_location, 0, id);
    for (int i = 0; i < 3; ++i) vm().write_word(unpack_memory_location, i + 1, it->second[size_t(i)]);
    return 1;
}

// 43 char_walk_to_door, belegt an der Exe (0x49cc20): wie 26 zu Punkt B des Türsatzes (Kopf + 0x40 + 0x80 je Satz),
// ohne den Raum zu verlassen (outro/e_throne: die Frauen gehen hinaus und werden hinter der Schwelle entfernt).
int32_t GameApiImpl::fn_43(int32_t a0, int32_t a1) {
    handled(43);
    Actor* a = actor(a0);
    const RoomExit* e = s_.room_ ? s_.room_->exit(a1) : nullptr;
    if (a && e && !s_.walk_to(*a, e->beyond)) s_.walk_to(*a, e->beyond, true);
    return 0;
}

// 44: Figur durch Ausgang n schicken (eigene Nummer aus Byte 3 der Türfläche, docs/module-navigation.md). Ein Held
// wechselt dann den Raum, andere Figuren verschwinden.
int32_t GameApiImpl::char_exit_door(int32_t char_ptr, int32_t door_number) {
    handled(44);
    Actor* a = actor(char_ptr);
    const RoomExit* e = s_.room_ ? s_.room_->exit(door_number) : nullptr;
    if (!a || !e) return 0;
    if (!s_.walk_to(*a, e->walk_to)) s_.walk_to(*a, e->walk_to, true);
    a->pending_exit = door_number;
    return 0;
}

// 160: Raumanimation <name>.smk im Raumordner an SMACKER_X/Y (Spielvariablen 22, 23; docs/module-video.md).
int32_t GameApiImpl::play_2d_anim(int32_t anim_name_ptr, int32_t on_repeat, int32_t /*a2*/, int32_t play_flag_ptr) {
    handled(160);
    if (!s_.room_) return 0;
    RoomAnim r;
    r.name = lower_ascii(str(anim_name_ptr));
    r.path = "levels/" + s_.room_->name + "/" + r.name + ".smk";
    r.x = vm().vars().global(kGameVarSmackerX);
    r.y = vm().vars().global(kGameVarSmackerY);
    r.loop = (on_repeat & 1) != 0;  // Exe 0x506f10: nur Bit 0 wiederholt, 0x80000000 (s_throne "throne") nicht
    r.start_tick = r.drawn_tick = s_.tick_;
    if (vm().is_data_address(play_flag_ptr)) {
        r.flag_ptr = play_flag_ptr;
        r.paused = vm().read_word(play_flag_ptr, 0) == 0;
    }
    const std::string full = s_.data_.path(r.path);
    if (r.name.empty() || !file_exists(full)) {
        log_line("play_2d_anim: %s fehlt", r.path.c_str());
        return 0;
    }
    try {
        MappedFile f(full);
        const SmackerHeader h = parse_smacker_header(f.view());
        // In der Schleife zählt auch das Ringbild mit (Bildnummern 0 bis frames): gno/screen6 wartet auf Bild 29 von
        // scr6pool (29 Bilder mit Ringbild). Ohne Schleife ist frames - 1 das letzte (s_throne: blood_a, Bild 49).
        r.frames = int(h.frames) + (r.loop && h.has_ring_frame() ? 1 : 0);
        r.frame_ms = h.frame_ms();
    } catch (const std::exception& e) {
        log_line("play_2d_anim %s: %s", r.path.c_str(), e.what());
        return 0;
    }
    r.handle = kRoomAnimBase + next_room_anim_++;
    vm().vars().set_object_field(r.handle, GameVars::kSmackObject, GameVars::kSmackFlags, on_repeat);
    auto& list = s_.room_anims_;
    list.erase(std::remove_if(list.begin(), list.end(), [&](const RoomAnim& o) { return o.name == r.name; }),
               list.end());
    list.push_back(r);
    return r.handle;
}

// 278 set_room_state (silver-sct func_116 hexadezimal): setzt room_state eines anderen Raums. Belegt
// (docs/funktionen.tsv): deadgate/boneyard loggt "set haven pondend to act3" vor 278(haven, pondend, 3).
int32_t GameApiImpl::fn_278(int32_t zone, int32_t room, int32_t state) {
    handled(278);
    vm().vars().set_scene_field(room_key(zone, room), GameVars::kRoomState, state);
    return 0;
}

// 279 set_room_cleared (Katalogname set_scene_overwrite_act), belegt: schreibt is_room_cleared (Raumfeld +44) eines
// anderen Raums; alle 6 Räume, die is_room_cleared == 2 abfragen, bekommen von 279 die 2 (docs/funktionen.tsv).
int32_t GameApiImpl::set_scene_overwrite_act(int32_t zone_name, int32_t room_name, int32_t value) {
    handled(279);
    vm().vars().set_scene_field(room_key(zone_name, room_name), GameVars::kRoomCleared, value);
    return 0;
}

// ---------------------------------------------------------------------------------------------------------
// Gegenstände: an ItemSink (game/items_system.h, docs/module-gegenstaende.md). Bedient die Senke eine Funktion
// nicht, zählt sie als Platzhalter und liefert den Wert der NullApi.

int32_t GameApiImpl::item(uint32_t function, const int32_t* args, size_t argc) {
    int32_t result = 0;
    if (s_.sinks_.items->item_call(s_, *this, function, args, argc, result)) {
        handled(function);
        return result;
    }
    // Ohne Gegenstände-Baustein beantwortet der Kampf, was er selbst kennt (174: Kampfausrüstung, Grundwaffe aus
    // fn_84), damit Raumskripte wie davhouse act2 auch in Sessions ohne ItemSystem weiterlaufen.
    if (s_.sinks_.combat->script_call(function, args, argc, result)) {
        handled(function);
        return result;
    }
    return placeholder(function, args, argc);
}

int32_t GameApiImpl::add_item_to_char(int32_t char_ptr, int32_t item_type, int32_t is_equiped, int32_t is_dropped) {
    const int32_t a[] = {char_ptr, item_type, is_equiped, is_dropped};
    return item(6, a, 4);
}

int32_t GameApiImpl::create_item(int32_t item_type) {
    return item(48, &item_type, 1);
}

int32_t GameApiImpl::fn_20(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return item(20, a, 2);
}

int32_t GameApiImpl::fn_56(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return item(56, a, 2);
}

int32_t GameApiImpl::fn_66(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return item(66, a, 2);
}

int32_t GameApiImpl::fn_155(int32_t a0, int32_t a1, int32_t a2) {
    const int32_t a[] = {a0, a1, a2};
    return item(155, a, 3);
}

int32_t GameApiImpl::fn_96(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return item(96, a, 2);
}

int32_t GameApiImpl::char_remove_magic_and_weapons(int32_t char_ptr) {
    return item(97, &char_ptr, 1);
}

int32_t GameApiImpl::fn_104(int32_t a0) {
    return item(104, &a0, 1);
}

int32_t GameApiImpl::fn_125(int32_t a0) {
    return item(125, &a0, 1);
}

int32_t GameApiImpl::put_item_in_position(int32_t position_ptr, int32_t item_id, int32_t flag1, int32_t flag2) {
    const int32_t a[] = {position_ptr, item_id, flag1, flag2};
    return item(154, a, 4);
}

int32_t GameApiImpl::get_char_item_if_equiped(int32_t char_ptr, int32_t item_type) {
    const int32_t a[] = {char_ptr, item_type};
    return item(174, a, 2);
}

int32_t GameApiImpl::fn_175(int32_t a0) {
    return item(175, &a0, 1);
}

int32_t GameApiImpl::get_char_item_if_exists(int32_t char_ptr, int32_t item_type) {
    const int32_t a[] = {char_ptr, item_type};
    return item(176, a, 2);
}

int32_t GameApiImpl::remove_item_from_pie(int32_t item_ptr) {
    return item(181, &item_ptr, 1);
}

int32_t GameApiImpl::fn_182(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return item(182, a, 2);
}

int32_t GameApiImpl::load_item(int32_t item_type) {
    return item(184, &item_type, 1);
}

int32_t GameApiImpl::fn_202(int32_t a0, int32_t a1, int32_t a2) {
    const int32_t a[] = {a0, a1, a2};
    return item(202, a, 3);
}

int32_t GameApiImpl::toggle_or_use_char_item(int32_t char_ptr, int32_t item_ptr) {
    const int32_t a[] = {char_ptr, item_ptr};
    return item(229, a, 2);
}

int32_t GameApiImpl::fn_247(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return item(247, a, 2);
}

int32_t GameApiImpl::fn_249(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return item(249, a, 2);
}

// Gegnergeneratoren (game/generators.h): 164 und 165 starten sie und liefern das Handle, 9 und 10 fragen das Ende, 290
// und 291 ob noch Wellen offen sind (belegt an den Funktionen der Exe, docs/module-kampf.md).
int32_t GameApiImpl::run_enemy_generator(int32_t script, int32_t delay) {
    handled(164);
    return s_.generators_->run_enemy(script, delay);
}
int32_t GameApiImpl::run_wandering_generator(int32_t script, int32_t delay) {
    handled(165);
    return s_.generators_->run_wandering(script, delay);
}
int32_t GameApiImpl::fn_9(int32_t a0) {
    handled(9);
    return s_.generators_->finished(a0) ? 1 : 0;
}
int32_t GameApiImpl::fn_10(int32_t a0) {
    handled(10);
    return s_.generators_->finished(a0) ? 1 : 0;
}
int32_t GameApiImpl::fn_290(int32_t a0) {
    handled(290);
    return s_.generators_->active(a0) ? 1 : 0;
}
int32_t GameApiImpl::fn_291(int32_t a0) {
    handled(291);
    return s_.generators_->active(a0) ? 1 : 0;
}

// 134 get_party_gold und 272 set_party_gold: das Gold der Gruppe liegt im ItemSystem (dockside, tavern01, rayalley).
int32_t GameApiImpl::fn_134() {
    return item(134, nullptr, 0);
}

int32_t GameApiImpl::fn_272(int32_t a0) {
    const int32_t a[] = {a0};
    return item(272, a, 1);
}

int32_t GameApiImpl::fn_253(int32_t a0, int32_t a1) {
    const int32_t a[] = {a0, a1};
    return item(253, a, 2);
}

// ---------------------------------------------------------------------------------------------------------
// Kampf (engine/game/combat.h, docs/module-kampf.md): Gegner sind Figuren mit Gegnertyp; Figur, Werte und
// Figurnummer kommen über CombatSink::enemy_character aus chartemp.sct und charstat.sct (engine/gamedata).
// Weitere Kampffunktionen (13, 15, 19, 47, 55, 72, 92, 214, ...) bedient CombatSystem über unhandled().

int32_t GameApiImpl::unhandled(uint32_t function, const int32_t* args, size_t argc) {
    int32_t result = 0;
    // Befehlslisten der Figuren (game/char_script.h): 263 und 277 setzen nur die Liste (Exe 0x468540, 0x468580).
    if ((function == 277 || function == 263) && argc >= 2) {
        s_.charscripts_->start(args[0], args[1], function == 277);
        handled(function);
        return 0;
    }
    // 166: steht die Liste der Figur auf Halt (Opcode 8)? (Exe 0x4683e0; rain/ratunder entfernt so die Rattenraptoren.)
    if (function == 166 && argc >= 1) {
        handled(function);
        return s_.charscripts_->halted(args[0]) ? 1 : 0;
    }
    if (s_.sinks_.combat->script_call(function, args, argc, result)) {
        handled(function);
        return result;
    }
    return NullApi::unhandled(function, args, argc);
}

// 67: Figur töten (Todesanimation, danach aus dem Raum; Helden bleiben liegen).
int32_t GameApiImpl::kill_char(int32_t char_ptr) {
    handled(67);
    s_.sinks_.combat->effect(67, &char_ptr, 1);
    if (!s_.combat_) {
        if (Actor* a = actor(char_ptr))
            if (!a->hero) a->gone = true;
    }
    return 0;
}

// 129: Zahl der lebenden Feinde im Raum (aft2arch, aftsquar, atro4: "== 0" als Bedingung für den nächsten Schritt).
int32_t GameApiImpl::get_num_of_enemies() {
    handled(129);
    return int32_t(s_.foes().size());
}

namespace {

// Figurnummer eines Gegners: Nummer aus charstat.sct plus zweites Argument von create_enemy. Beleg davhouse act2:
// create_enemy(156, 0, ...) und (156, 3, ...) sind die beiden Grunts, auf die das Skript mit
// is_char_handle_in_level(4128768) und (4128771) wartet (SGRUNT = 63 << 16, Test combat_handles).
void set_enemy_handle(Actor& a, int32_t id) {
    if (a.set && a.set->char_handle > 0) a.handle_id = a.set->char_handle + id;
}

}  // namespace

int32_t GameApiImpl::create_enemy(int32_t enemy_type, int32_t id, int32_t position_ptr, int32_t face) {
    handled(151);
    Vec3 pos;
    const bool has = resolve_pos(position_ptr, pos);
    std::string who = s_.sinks_.combat->enemy_character(enemy_type);
    const bool visible = !who.empty();
    if (!visible) who = "gegner" + std::to_string(enemy_type);
    Actor& a = s_.create_actor(who, pos, float(face), enemy_type);
    a.enemy = true;
    set_enemy_handle(a, id);
    if (!visible) a.set = nullptr, a.stand_anim.clear(), a.anim.clear();
    Vec3 g;
    if (has && s_.room_ && s_.room_->mesh.ground(pos, g) && std::fabs(g.y - pos.y) < 300) a.position = g;
    join_if_hero(a, who);  // 205 "hsekune": palace/s_throne holt Sekune zu David, wenn er allein ist
    return a.handle;
}

int32_t GameApiImpl::create_enemy_through_door(int32_t enemy_type, int32_t id, int32_t door, int32_t face) {
    handled(150);
    std::string who = s_.sinks_.combat->enemy_character(enemy_type);
    const bool visible = !who.empty();
    if (!visible) who = "gegner" + std::to_string(enemy_type);
    Arrival arr;
    Vec3 start;
    const bool through = s_.room_ && find_arrival(s_.room_->walk, door, arr);
    if (through) s_.room_->mesh.ground(arr.start, start);
    Actor& a = s_.create_actor(who, start, float(face), enemy_type);
    a.enemy = true;
    set_enemy_handle(a, id);
    if (!visible) a.set = nullptr, a.stand_anim.clear(), a.anim.clear();
    if (through) s_.walk_to(a, arr.arrive);
    return a.handle;
}

// 199: src greift dest an, bis anders befohlen (fn_214 beendet das, davhouse act2).
int32_t GameApiImpl::char_attack(int32_t src_char, int32_t dest_char) {
    handled(199);
    s_.sinks_.combat->attack(src_char, dest_char, 0);
    return 0;
}

// ---------------------------------------------------------------------------------------------------------
// Ton (docs/module-ton.md): Sätze aus sound/sfxdefs.sct, Musik sound/<name>.wav.

int32_t GameApiImpl::stop_bgm(int32_t /*unknown*/) {
    handled(88);
    s_.music_.clear();
    s_.sinks_.audio->play_music(std::string());
    return 0;
}

int32_t GameApiImpl::play_loaded_sound(int32_t sound_num, int32_t mode, int32_t sound_set, int32_t pos_ptr) {
    handled(162);
    const int32_t h = kSoundBase + next_sound_++;
    Vec3 p;
    const bool has_pos = pos_ptr != 0 && resolve_pos(pos_ptr, p);
    s_.sinks_.audio->play_sound(h, sound_set, sound_num, mode == -1, has_pos, p);
    if (mode == -1) s_.loop_sounds_[h] = {sound_set, sound_num, has_pos, p};  // für Spielstände
    return h;
}

// 189: lädt einen Tonsatz; die Engine braucht nichts zu laden (Töne werden beim Spielen gelesen).
int32_t GameApiImpl::load_sound_set(int32_t /*sound_num*/) {
    handled(189);
    return 0;
}

// 200: Musik. Rückgabe 1, wenn das Stück wechselt, 0 bei gleichem Namen (davhouse: if(play_bgm("VERDANTE"))
// {...}; vermutet, docs/module-ton.md "Rückgabewert meldet, ob gewechselt wurde").
int32_t GameApiImpl::play_bgm(int32_t name_ptr) {
    handled(200);
    const std::string name = str(name_ptr);
    if (lower_ascii(name) == lower_ascii(s_.music_)) return 0;
    s_.music_ = name;
    s_.sinks_.audio->play_music(name);
    return 1;
}

int32_t GameApiImpl::set_sound_volume(int32_t sound_ptr, int32_t volume) {
    handled(284);
    s_.sinks_.audio->set_volume(sound_ptr, volume);
    return 0;
}

int32_t GameApiImpl::stop_playing_sound(int32_t sound_ptr) {
    handled(293);
    s_.loop_sounds_.erase(sound_ptr);
    s_.sinks_.audio->stop_sound(sound_ptr);
    return 0;
}

// ---------------------------------------------------------------------------------------------------------
// Kamera

int32_t GameApiImpl::is_not_force_scrolling() {
    handled(94);
    return s_.force_scroll_ ? 0 : 1;
}

int32_t GameApiImpl::force_scroll_to_pos(int32_t pos_ptr) {
    handled(255);
    Vec3 p;
    float px = 0, py = 0, depth = 0;
    if (!s_.room_ || !resolve_pos(pos_ptr, p) || !s_.room_->projection.project(p, px, py, depth)) return 0;
    s_.force_x_ = int(std::lround(px)) - s_.view_.width / 2;
    s_.force_y_ = int(std::lround(py)) - s_.view_.height / 2;
    s_.force_scroll_ = true;
    s_.force_speed_ = s_.force_follow_ = 0;
    return 0;
}

// 287 (Exe 0x501b60) und 288 (0x501bf0): Kamerafahrt zu einer Lage bzw. hinter einer Figur her mit Höchsttempo
// `speed` (16.16, Pixel je Takt; 255 fährt mit 4,0). Die Fahrt endet, sobald das Ziel im mittleren Fenster von 240
// Pixeln liegt.
int32_t GameApiImpl::set_input_sys_2_if_pos_occupied(int32_t position_ptr, int32_t speed) {
    handled(287);
    Vec3 p;
    if (resolve_pos(position_ptr, p)) pan_to(p, speed, 0);
    return 0;
}

int32_t GameApiImpl::fn_288(int32_t target_ptr, int32_t speed) {
    handled(288);
    // Die Skripte geben get_char_movement_ptr(Figur), die Kamera folgt dann der Figur.
    const bool follows = target_ptr >= kPosBase && target_ptr < kPosBase + 0x01000000;
    if (const Actor* c = actor(follows ? kActorBase + (target_ptr - kPosBase) : target_ptr)) {
        pan_to(c->position, speed, c->handle);
    } else if (vm().is_data_address(target_ptr)) {
        // palace/s_throne gibt statt einer Figur ein Feld mit der Lage als Gleitkommazahlen.
        float v[3];
        for (int i = 0; i < 3; ++i) {
            const int32_t w = vm().read_word(target_ptr, i);
            std::memcpy(&v[i], &w, 4);
        }
        pan_to({v[0], v[1], v[2]}, speed, 0);
    }
    return 0;
}

void GameApiImpl::pan_to(const Vec3& p, int32_t speed, int32_t follow) {
    float px = 0, py = 0, depth = 0;
    if (!s_.room_ || speed <= 0 || !s_.room_->projection.project(p, px, py, depth)) return;
    s_.force_x_ = int(std::lround(px)) - s_.view_.width / 2;
    s_.force_y_ = int(std::lround(py)) - s_.view_.height / 2;
    s_.force_scroll_ = true;
    s_.force_speed_ = speed;
    s_.force_follow_ = follow;
}

// ---------------------------------------------------------------------------------------------------------
// Dialog (game/dialog_runner.h, Belege in docs/module-dialoge.md). Namen nach silver-sct, Bedeutung der
// unbenannten Funktionen aus ihren Fundstellen erschlossen (vermutet, Gegenprobe in den Skripten genannt).

int32_t GameApiImpl::start_dialog(int32_t start_dialog, int32_t end_dialog) {
    handled(75);
    s_.dialog_->script_start(str(start_dialog), str(end_dialog));
    return 0;
}

// 110: nächstes Thema eines Ereignisses für den nächsten Klickdialog, Rückgabe = seine Nummer (Chronist: wird als
// chronicler_variation gemerkt und beim nächsten Betreten mit 269 gesetzt). Am letzten Thema bleibt es stehen.
int32_t GameApiImpl::load_next_dialog(int32_t dialog_name_ptr_1, int32_t dialog_name_ptr_2) {
    handled(110);
    return s_.dialog_->load_next(str(dialog_name_ptr_1), str(dialog_name_ptr_2));
}

int32_t GameApiImpl::resume_conversation() {
    handled(223);
    s_.dialog_->resume();
    return 0;
}

// 264 (silver-sct func_108): Auslöser aller Klickdialoge des Raums ("ACT_3"; dockside setzt ihn vor den
// Gesprächen mit dem Kapitän, dessen Ereignisse DVDCAP:ACT_3 heißen).
int32_t GameApiImpl::fn_264(int32_t a0) {
    handled(264);
    s_.dialog_->set_room_trigger(vm().is_data_address(a0) ? str(a0) : std::string());
    return 0;
}

// 268 (silver-sct func_10c): Auslöser einer Figur (burntedg: NMAYOR "act2" nach dem Gespräch, dazu gibt es kein
// Ereignis, er spricht also nicht mehr); 0 = wieder der Auslöser des Raums (Chronist: 0, Ereignis DVDCHR:NULL).
int32_t GameApiImpl::fn_268(int32_t a0, int32_t a1) {
    handled(268);
    if (actor(a0)) s_.dialog_->set_char_trigger(a0, vm().is_data_address(a1) ? str(a1) : std::string());
    return 0;
}

int32_t GameApiImpl::load_dialog_by_number(int32_t dialog_name_ptr_1, int32_t dialog_name_ptr_2, int32_t dialog) {
    handled(269);
    s_.dialog_->load_by_number(str(dialog_name_ptr_1), str(dialog_name_ptr_2), dialog);
    return 0;
}

// 74 (func_4a): Antwort auf die letzte Frage, 1 ja, 0 nein, -1 offen (switch(74) case 1 / case 0 in 12 Fundstellen).
int32_t GameApiImpl::fn_74() {
    handled(74);
    return s_.dialog_->answer();
}

// 109 get_dialog_answer, belegt an der Exe (0x49e980): ohne Dialog 0, an einem BREAKn n, sonst eine Zahl, auf die kein
// Skript wartet (64). davhouse fragt 1 bis 4 nacheinander ab, palace/s_throne wartet mit 0 auf das Ende.
int32_t GameApiImpl::fn_109() {
    handled(109);
    return s_.dialog_->script_break();
}

// 210, belegt an der Exe (0x4a1510): Dialog und Textfeld wegräumen, das Eingabesystem bleibt, wie es ist
// (davhouse nach jeder Übung, palace/s_throne, wenn William bei Silver ankommt).
int32_t GameApiImpl::fn_210() {
    handled(210);
    s_.dialog_->abort();
    return 0;
}

// Schwelle der Exe (0x495290) für 138 und 299: kein Quader, sondern zwei Punkte A und B. Wahr, wenn p in der
// Draufsicht links der Strecke von A nach B liegt; y zählt nicht.
bool GameApiImpl::past_line(int32_t line_ptr, const Vec3& p) {
    if (!vm().is_data_address(line_ptr)) return false;
    const float ax = float(vm().read_word(line_ptr, 0)), az = float(vm().read_word(line_ptr, 2));
    const float bx = float(vm().read_word(line_ptr, 3)), bz = float(vm().read_word(line_ptr, 5));
    return (bx - ax) * (p.z - az) - (bz - az) * (p.x - ax) > 0;
}

// 138 is_party_in_box (Exe 0x49f0c0): der erste Held hinter der Schwelle.
int32_t GameApiImpl::fn_138(int32_t line_ptr) {
    handled(138);
    for (const PartyMember& m : s_.party_)
        if (const Actor* a = s_.actor(m.handle))
            if (past_line(line_ptr, a->position)) return m.handle;
    return 0;
}

// 299 is_char_in_area (Exe 0x4a2a50): dieselbe Schwelle für eine Figur.
int32_t GameApiImpl::fn_299(int32_t a0, int32_t a1) {
    handled(299);
    const Actor* a = actor(a0);
    return a && past_line(a1, a->position) ? 1 : 0;
}

// 139 is_path_target_reached, belegt an der Exe (0x49f1b0): 1, wenn kein Held mehr unterwegs ist.
int32_t GameApiImpl::fn_139() {
    handled(139);
    for (const PartyMember& m : s_.party_)
        if (const Actor* a = s_.actor(m.handle))
            if (!a->dead && a->moving()) return 0;
    return 1;
}

// 219 (func_db): Antwort zurücksetzen (folgt in allen 20 Fundstellen auf die Auswertung von 74).
int32_t GameApiImpl::fn_219() {
    handled(219);
    s_.dialog_->clear_answer();
    return 0;
}

// 295 is_char_clicked, belegt (0x4a2970): clicked_character ist die Figur, das Eingabesystem steht auf Gespräch (4) und
// dieses Gespräch hat der Klick auf sie begonnen (0x6d3b1c, gesetzt in 0x49d240, gelöscht am Gesprächsende 0x49d2d3).
// Ohne das fragte der Kapitän in rain/tavern01 nach seinem Gespräch endlos weiter.
int32_t GameApiImpl::fn_295(int32_t a0) {
    handled(295);
    const bool talking = a0 != 0 && s_.dialog().active() && s_.dialog().partner() == a0;
    return talking && s_.vars_.global(GameVars::kClickedCharacter) == a0 ? 1 : 0;
}

// 92 (func_5c): Einmal-Animation der Figur fertig (vermutet: folgt in den Skripten auf play_char_anim, boilintr
// wartet so auf "jangive", bevor der Dialog weitergeht).
int32_t GameApiImpl::fn_92(int32_t a0) {
    handled(92);
    const Actor* a = actor(a0);
    return a && !a->one_shot ? 1 : 0;
}

// 101 (func_65) mit Feld 13: Zustand einer Figur; 17 heißt "im Gespräch" (vermutet: alle 13 Fundstellen mit Feld 13
// vergleichen mit 17 und stehen vor der Auswertung eines Klickdialogs, rayalley "talking to villager"). Andere Felder
// (2: KI-Zustand der Endgegner, combat_boss.cpp) gehen an den Kampf.
int32_t GameApiImpl::fn_101(int32_t a0, int32_t a1) {
    if (a1 == 13) {
        handled(101);
        return s_.dialog_->active() && s_.dialog_->partner() == a0 ? 17 : 0;
    }
    const int32_t a[] = {a0, a1};
    return unhandled(101, a, 2);
}

// 171 (func_ab): ist ein Held der Gruppe höchstens a0 Einheiten (waagrecht) von der Lage a1 entfernt? (vermutet:
// burntedg "in radius" mit 1400 um den Bürgermeister, danach spricht er die Gruppe an; 35 Fundstellen, immer
// Abstand und Lage).
int32_t GameApiImpl::fn_171(int32_t a0, int32_t a1) {
    handled(171);
    Vec3 p;
    if (!resolve_pos(a1, p)) return 0;
    for (const PartyMember& m : s_.party_)
        if (const Actor* a = s_.actor(m.handle))
            if (dist_xz(a->position, p) <= float(a0)) return m.handle;  // die Figur (atro/atro4 gibt sie an 250 weiter)
    return 0;
}

// ---------------------------------------------------------------------------------------------------------
// Sonstiges

// 273/118: Eingabesystem (davhouse: 2 während der Anfangsszene, 1 danach, wartet auf != 4 nach dem Dialog).
// Nur gemerkt; ob 2 die Spielereingabe sperrt, ist offen.
int32_t GameApiImpl::get_input_sys() {
    handled(118);
    return s_.input_system_;
}

int32_t GameApiImpl::set_input_system(int32_t type) {
    handled(273);
    // Während eines Dialogs bleibt es bei 4; der Wert gilt danach (docs/module-dialoge.md, eigene Wahl).
    if (s_.dialog_->blocks_input())
        s_.dialog_->set_saved_input(type);
    else
        s_.input_system_ = type;
    return 0;
}

// 213, 297, 298: ein Zeitgeber für alle Skripte (belegt, 0x4a1570, 0x4a2b20, 0x4a2b40: Takte seit 213, "mindestens").
int32_t GameApiImpl::reset_local_timer() {
    handled(213);
    s_.local_timer_ = s_.tick_;
    return 0;
}

int32_t GameApiImpl::is_local_timer_greater_than(int32_t time) {
    handled(297);
    return s_.tick_ - s_.local_timer_ >= time ? 1 : 0;
}

int32_t GameApiImpl::is_local_timer_between(int32_t min_time, int32_t max_time) {
    handled(298);
    const int64_t t = s_.tick_ - s_.local_timer_;
    return t >= min_time && t <= max_time ? 1 : 0;
}

int32_t GameApiImpl::log_string(int32_t some_string) {
    handled(205);
    static int logged = 0;
    if (logged < 200) {
        ++logged;
        log_line("Skript %s: log_string(\"%s\")", s_.room_ ? s_.room_->name.c_str() : "?", str(some_string).c_str());
    }
    return 0;
}

}  // namespace silver::game
