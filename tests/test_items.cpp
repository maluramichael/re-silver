// Gegenstände (engine/game/items_*, docs/module-gegenstaende.md) ohne Fenster: Skriptfunktionen geben Gegenstände,
// Ausrüsten, Tränke, Aufheben im Raum, Schlüssel und Ausgänge, alle Gegenstandsnummern der Skripte, Handel, Zustand
// schreiben und lesen.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "assets/game_data.h"
#include "assets/model.h"
#include "check.h"
#include "core/file.h"
#include "game/camp.h"
#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/dialog_trade.h"
#include "game/game_api_impl.h"
#include "game/game_session.h"
#include "game/items_data.h"
#include "game/items_state.h"
#include "game/items_system.h"
#include "game/items_view.h"
#include "game/savegame.h"
#include "game/story.h"
#include "game/trade_cart.h"
#include "gamedata/game_database.h"
#include "script/game_vars.h"
#include "ui/hud.h"
#include "ui/inventory.h"
#include "ui/pie_menu.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;
using silver::test::wait_doors;

namespace {

std::string fmt(const char* f, double a = 0, double b = 0, double c = 0) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), f, a, b, c);
    return buf;
}

// Spieldaten einmal je Lauf (load_game_database braucht einige hundert Millisekunden).
struct Shared {
    std::unique_ptr<GameData> data;
    std::unique_ptr<GameDatabase> db;
    ItemsData items_data;
};

Shared& shared(const std::string& game_dir) {
    static std::map<std::string, std::unique_ptr<Shared>> cache;
    std::unique_ptr<Shared>& s = cache[game_dir];
    if (!s) {
        s.reset(new Shared);
        s->data.reset(new GameData(game_dir));
        s->db.reset(new GameDatabase(load_game_database(*s->data)));
        s->items_data = load_items_data(*s->data);
    }
    return *s;
}

// Merkt die Tonnummern, die die Logik spielen lässt.
struct Sounds : AudioSink {
    std::vector<std::pair<int, int>> played;  // Satz, Nummer
    void play_sound(int32_t, int32_t set, int32_t number, bool, bool, const Vec3&) override {
        played.push_back({set, number});
    }
};

// Session mit ItemSystem als Senke.
struct World {
    Shared& sh;
    ItemSystem items;
    Sounds sounds;
    GameSession s;
    GameApiImpl api;  // eigene GameApi auf derselben Session: ruft die Skriptfunktionen wie ein Raumskript

    explicit World(const std::string& game_dir)
        : sh(shared(game_dir)), items(*sh.db, sh.items_data), s(*sh.data, sinks(items, sounds)), api(s) {}
    static GameSession::Sinks sinks(ItemSystem& i, Sounds& a) {
        GameSession::Sinks k;
        k.items = &i;
        k.audio = &a;
        return k;
    }
    const Actor& david() const { return *s.primary_actor(); }
    int32_t david_handle() const { return s.primary_actor()->handle; }
    // Ausrüstung nach der Truhe in Davids Haus (verdante/davinner).
    void sword_and_shield() {
        items.new_game();
        items.give("david", 16);
        items.give("david", 48);
    }
};

uint32_t global_var(const char* name) {
    for (uint32_t b = 0; b < GameVars::kGlobalCount; ++b)
        if (global_var_name(b) && std::string(global_var_name(b)) == name) return b;
    return GameVars::kGlobalCount;
}

float dist_xz(const Vec3& a, const Vec3& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

}  // namespace

// 248 show_item_received (rain/tavern01: Feuerschwert): Bild und Name oben rechts für die genannten Takte.
SILVER_TEST_DATA(items_show_received) {
    World w(game_dir);
    w.s.start_in("gno/boilarea", -1, 2);
    w.api.fn_248(74, 200);
    check(w.items.state().picked_up == 74 && w.items.state().picked_up_until == w.s.ticks() + 200,
          "248: Gegenstand 74 für 200 Takte");
    ui::PartyView view;
    fill_item_view(w.s, w.items, 0, view);
    check(view.picked_up.valid() && !view.picked_up_name.empty(), "Anzeige hat Bild und Name");
    const std::vector<std::string> lines = ui::item_name_lines(
        "Gro\xdf"
        "es F\xfcll-Horn der Zeit");
    check(lines == std::vector<std::string>({std::string("GRO\xdf") + "ES", "F\xdcLL-", "HORN", "DER", "ZEIT"}),
          "ein Wort je Zeile, groß in Windows-1252, ß bleibt");
}

// Tabellen: door_key.sct (Schlösser) und ammo_list_p (Munition).
SILVER_TEST_DATA(items_tables) {
    Shared& sh = shared(game_dir);
    const ItemsData& d = sh.items_data;
    for (const std::string& w : d.warnings) check(false, "Warnung: " + w);
    check(d.door_keys.size() == 20, fmt("door_key.sct: %.0f Schlösser (erwartet 20)", double(d.door_keys.size())));
    int keys = 0;
    for (const DoorKey& k : d.door_keys) {
        const ItemInfo* i = sh.db->item(k.item);
        if (i && (i->kind == ItemKind::Key || k.item == 99)) ++keys;
    }
    check(keys == int(d.door_keys.size()), "alle Schlösser nennen einen Schlüssel aus item_table (oder 99 Zauberhorn)");
    const DoorKey* s3 = d.door_key("gno/screen3", 1);
    check(s3 && s3->item == 57, "gno/screen3 Ausgang 1: Silberschlüssel 57 (den der Hauswart in boilintr gibt)");
    const DoorKey* ent = d.door_key("gno/entrance", 2);
    check(ent && ent->item == 56 && ent->flag == 1, "gno/entrance Ausgang 2: Goldschlüssel 56, Merker 1");
    const AmmoKind* money = d.ammo_kind("Money");
    const AmmoKind* arrows = d.ammo_kind("Arrows");
    check(money && money->max == 1000000, "ammo_list_p: Money höchstens 1000000");
    check(arrows && arrows->max == 105 && arrows->per_pickup == 15, "ammo_list_p: Arrows 105, 15 je Fund");
    check(d.ammo.size() == 6, fmt("ammo_list_p: %.0f Arten", double(d.ammo.size())));
}

// Skriptfunktionen geben Gegenstände: add_item_to_char an David, Gold aus dem Mengenargument, create_item findet
// ihn, get_char_item_if_exists/_if_equiped, remove_item_from_pie.
SILVER_TEST_DATA(items_script_gives) {
    World w(game_dir);
    w.s.start_in("gno/boilarea");
    const int32_t d = w.david_handle();
    check(w.api.create_item(57) == 0, "create_item(57) vor dem Geben: 0 (Gruppe hat keinen Silberschlüssel)");
    const int32_t key = w.api.add_item_to_char(d, 57, 0, 0);  // boilintr: der Hauswart gibt den Schlüssel
    check(key != 0, "add_item_to_char(David, 57, 0, 0) liefert eine Kennung");
    check(w.items.party_has(w.s, 57), "David hat den Silberschlüssel");
    check(w.api.create_item(57) == key, "create_item(57) findet ihn (Kennung gleich)");
    check(w.api.get_char_item_if_exists(d, 57) == key, "get_char_item_if_exists(David, 57)");
    check(w.api.get_char_item_if_equiped(d, 57) == 0, "Schlüssel ist nicht ausgerüstet");
    w.api.fn_249(key, 100);
    check(w.items.state().picked_up == 57, "fn_249(Gegenstand, 100): oben rechts angezeigt");
    w.api.add_item_to_char(d, ItemSystem::kGold, 0x00320201, 0);  // 50 Gold wie barabott, adesew11
    check(w.items.state().gold == 50, fmt("Gold aus dem hohen Halbwort: %.0f (erwartet 50)", w.items.state().gold));
    const int32_t sc = w.api.add_item_to_char(d, 24, 1, 0);  // h_camptp: Spezial "Netz des Todes", nur Rucksack
    check(sc != 0 && w.api.get_char_item_if_equiped(d, 24) == 0,
          "add_item_to_char(David, 24, 1, 0): nicht ausgerüstet");
    const int32_t sw = w.api.add_item_to_char(d, 16, 0, 1);  // viertes Argument rüstet aus (0x48cba0)
    check(w.api.get_char_item_if_equiped(d, 16) == sw, "add_item_to_char(David, 16, 0, 1): ausgerüstet");
    w.api.remove_item_from_pie(key);
    check(!w.items.party_has(w.s, 57) && w.api.create_item(57) == 0, "remove_item_from_pie nimmt den Schlüssel weg");
    check(w.s.handled_counts().count(6) && w.s.placeholder_counts().count(6) == 0,
          "add_item_to_char zählt als bedient, nicht als Platzhalter");
}

// Ausrüsten: Waffe wechselt, Schild und Fernwaffe schließen sich aus (Handbuch S. 11), Tausch zwischen Helden.
SILVER_TEST_DATA(items_equip) {
    World w(game_dir);
    w.sword_and_shield();
    w.s.start_in("gno/boilarea");
    w.s.add_hero("hsekune");
    const int32_t d = w.david_handle();
    const std::string dk = ItemSystem::hero_key(w.david());
    check(dk == "david", "Schlüssel des Helden: david");
    check(w.items.party_has(w.s, 16) && w.items.party_has(w.s, 48), "David trägt Kurzschwert und Holzschild");
    check(!w.items.equipped(dk, EquipSlot::Weapon), "nichts ausgerüstet (davhouse act1 fragt danach)");
    const int32_t sword = w.api.create_item(16);
    check(w.items.use(w.s, d, sword), "Kurzschwert benutzen = ausrüsten");
    check(w.api.get_char_item_if_equiped(d, 16) == sword, "get_char_item_if_equiped(David, 16) nach dem Ausrüsten");
    check(w.items.in_hand(dk) && w.items.in_hand(dk)->type == 16, "in der Hand: Kurzschwert");
    const int32_t broad = w.items.give(dk, 17);
    w.items.use(w.s, d, broad);
    check(w.items.equipped(dk, EquipSlot::Weapon)->type == 17, "Breitschwert ausgerüstet: Waffe gewechselt");
    check(w.api.get_char_item_if_equiped(d, 16) == 0, "Kurzschwert danach abgelegt");
    w.items.use(w.s, d, w.api.create_item(48));
    check(w.items.equipped(dk, EquipSlot::Shield) != nullptr, "Holzschild ausgerüstet");
    const int32_t bow = w.items.give(dk, 10);
    w.items.use(w.s, d, bow);
    check(w.items.equipped(dk, EquipSlot::Ranged) && !w.items.equipped(dk, EquipSlot::Shield),
          "Kurzbogen ausgerüstet: Schild abgelegt (beide Hände)");
    check(w.items.in_hand(dk)->type == 10, "in der Hand: Bogen (zuletzt gezogen)");
    w.items.use(w.s, d, bow);
    check(!w.items.equipped(dk, EquipSlot::Ranged), "nochmals benutzen: abgelegt");
    w.api.char_remove_magic_and_weapons(d);
    check(!w.items.equipped(dk, EquipSlot::Weapon), "char_remove_magic_and_weapons legt die Waffe ab");
    // Tausch: Sekune rüstet Davids Kurzschwert aus, es wechselt zu ihr.
    const Actor* sek = nullptr;
    for (const PartyMember& m : w.s.party())
        if (m.handle != d) sek = w.s.actor(m.handle);
    check(sek != nullptr, "Sekune in der Gruppe");
    if (sek) {
        const std::string sk = ItemSystem::hero_key(*sek);
        w.items.use(w.s, sek->handle, sword);
        check(w.items.equipped(sk, EquipSlot::Weapon) && w.items.equipped(sk, EquipSlot::Weapon)->uid == sword,
              "Sekune rüstet Davids Kurzschwert aus: es gehört jetzt ihr");
        check(w.items.hero_items(dk).size() + w.items.hero_items(sk).size() == 4, "nichts verloren beim Tausch");
        check(w.api.get_char_item_if_exists(d, 16) == sword, "get_char_item_if_exists sucht im Rucksack der Gruppe");
    }
}

// Tränke und Nahrung heilen (Wort 20 über rules::heal_amount), Magietrank füllt Magie.
SILVER_TEST_DATA(items_consume) {
    World w(game_dir);
    w.s.start_in("gno/boilarea");
    const int32_t d = w.david_handle();
    Actor* a = w.s.mutable_actor(d);
    const int max = a->hp_max;
    check(max >= 96, fmt("David: %.0f Lebenspunkte (david.sct)", max));
    a->hp = 10;
    const int32_t pot = w.api.add_item_to_char(d, 32, 0, 0);
    w.api.add_item_to_char(d, 32, 0, 0);
    check(w.items.state().find(pot)->count == 2, "zwei Heiltränke stapeln sich");
    check(w.items.use(w.s, d, pot), "Heiltrank trinken");
    check(a->hp == std::min(max, 130), fmt("Heiltrank heilt 120, höchstens bis zum Maximum: %.0f", a->hp));
    check(w.items.state().find(pot)->count == 1, "ein Heiltrank übrig");
    a->hp = 10;
    const int32_t apple = w.items.give("david", 40);
    w.items.use(w.s, d, apple);
    check(a->hp == 30, fmt("Apfel heilt 20: %.0f", a->hp));
    check(w.api.create_item(40) == 0, "Apfel aufgegessen");
    a->hp = max - 5;
    w.items.use(w.s, d, w.items.give("david", 47));
    check(a->hp == max, "Hähnchenkeule heilt höchstens bis zum Maximum");
    a->mp = 0;
    w.items.use(w.s, d, w.items.give("david", 33));
    check(a->mp == 40 || a->mp == a->mp_max, fmt("Magietrank: %.0f Magiepunkte", a->mp));
    w.items.use(w.s, d, w.items.give("david", 34));
    check(w.items.state().effects.size() == 1, "Stärketrank: Wirkung läuft");
}

// Gegenstand im Raum: put_item_in_position legt ihn hin, fn_175 findet ihn, Klick-Aufheben nach dem Hinlaufen,
// erneutes Hinlegen beim Wiederbetreten bleibt aus.
SILVER_TEST_DATA(items_ground_pickup) {
    World w(game_dir);
    w.s.start_in("gno/boilarea", -1, 2);  // Zustand 2: ohne die Tür-Szene des ersten Besuchs (game_group_walk)
    const int32_t d = w.david_handle();
    const Vec3 start = w.david().position;
    // Ziel: ein Punkt 300 Einheiten neben David auf dem Laufnetz.
    Vec3 spot = start;
    bool found = false;
    for (float dx : {300.0f, -300.0f, 0.0f}) {
        for (float dz : {0.0f, 300.0f, -300.0f}) {
            FloorHit h = w.s.room().mesh.raycast(Vec3{start.x + dx, start.y + 500, start.z + dz}, Vec3{0, -1, 0});
            if (h.hit && std::fabs(h.point.y - start.y) < 40 && (dx != 0 || dz != 0)) {
                spot = h.point;
                found = true;
                break;
            }
        }
        if (found) break;
    }
    check(found, "Bodenpunkt neben David gefunden");
    // Skriptweg: put_item_in_position an Davids Lage (Zeiger aus get_char_pos, solange David dort steht).
    const int32_t pos_ptr = w.api.get_char_pos(d);
    const int32_t k = w.api.put_item_in_position(pos_ptr, 57, 0, 0);  // boilarea: Silberschlüssel am Boden
    check(k != 0, "put_item_in_position(Lage, 57, 0, 0) liefert eine Kennung");
    check(w.api.put_item_in_position(pos_ptr, 57, 0, 0) == k, "zweimal hinlegen: derselbe Gegenstand");
    check(w.items.pick_up(w.s, d, k), "Silberschlüssel aufheben");
    check(w.api.put_item_in_position(pos_ptr, 57, 0, 0) == 0, "aufgehobener Gegenstand kommt nicht wieder");
    // Gegenstand aus dem Rucksack ablegen (Oberfläche): Apfel an spot.
    const int32_t apple = w.items.give("david", 40);
    const int32_t g = w.items.drop(w.s, apple, spot);
    check(g != 0 && w.items.ground_items("gno/boilarea").size() == 1, "Apfel liegt im Raum");
    check(w.api.fn_175(40) == g, "fn_175(40): Apfel liegt hier");
    // Klick auf den Apfel: hinlaufen, aufheben.
    w.items.request_pickup(w.s, d, g);
    w.s.submit(Command::move_to(spot, false));
    int t = 0;
    for (; t < 400 && w.items.pending_pickup(d); ++t) w.s.tick();
    check(!w.items.pending_pickup(d) && w.items.party_has(w.s, 40), fmt("Apfel nach %.0f Takten aufgehoben", t));
    check(dist_xz(w.david().position, spot) <= ItemSystem::kPickupReach + 1, "David stand dabei am Apfel");
    check(w.items.state().picked_up == 40, "aufgehobener Gegenstand oben rechts (Handbuch S. 9)");
    check(w.api.fn_175(40) == 0, "fn_175(40): Apfel liegt nicht mehr");
    check(w.items.ground_items("gno/boilarea").empty(), "Boden leer");
}

// Karte 3382: davinner legt den Apfel mit create_char("iapple") an. Er muss ein Gegenstand am Boden sein (Handzeiger,
// Klick, Aufheben), keine Figur.
SILVER_TEST_DATA(items_char_prefix_i_is_ground_item) {
    World w(game_dir);
    w.s.start_in("verdante/davinner");
    const std::vector<const ItemInstance*> ground = w.items.ground_items("verdante/davinner");
    int apples = 0;
    for (const ItemInstance* it : ground)
        if (it->type == 40) ++apples;
    check(apples == 1, fmt("davinner: ein Apfel (Nummer 40) am Boden, gefunden %.0f", apples));
    for (const auto& kv : w.s.actors()) check(kv.second.id != "iapple", "iapple ist keine Figur");
    const ItemInstance* apple = nullptr;
    for (const ItemInstance* it : ground)
        if (it->type == 40) apple = it;
    if (!apple) return;
    check(w.items.pick_up(w.s, w.david_handle(), apple->uid) && w.items.party_has(w.s, 40), "Apfel aufgehoben");
}

// Karte 3383: die Truhe in davinner (btreasure) lief als Schleife und klappte ständig von allein auf und zu. Ihr Stehen
// ist flipopen (Figurenskript), ohne Schleifenkennzeichen: geschlossen auf Bild 0 stehen, beim Öffnen einmal ablaufen
// und offen bleiben.
SILVER_TEST_DATA(items_chest_stays_closed_until_opened) {
    World w(game_dir);
    w.s.start_in("verdante/davinner");
    const Actor* chest = nullptr;
    for (const auto& kv : w.s.actors())
        if (kv.second.id == "btreasure") chest = &kv.second;
    check(chest != nullptr, "davinner: Truhe btreasure da");
    if (!chest) return;
    const int32_t h = chest->handle;
    check(chest->set && !chest->set->stand_loop, "Stehen der Truhe ist keine Schleife");
    for (int i = 0; i < 120; ++i) w.s.tick();
    check(w.s.actor(h)->frame == 0, fmt("nach 120 Takten noch geschlossen (Bild %.0f)", w.s.actor(h)->frame));
    w.api.add_item_to_char(h, 40, 0, 0);
    check(w.items.loot(w.s, w.david_handle(), h), "Truhe öffnen");
    for (int i = 0; i < 200; ++i) w.s.tick();
    const Actor* c = w.s.actor(h);
    check(c->frame >= c->anim_frames - 1, fmt("offen: Deckel auf dem letzten Bild (%.0f)", c->frame));
}

// Verschlossene Truhe: spires/entrance Zustand 1 setzt object_p+24 Bit 12 und den Schlüssel 64 (SCRIPT_5). Ohne
// Schlüssel bleibt sie zu, mit Schlüssel klappt sie auf (Zustand 11, 12, 15) und wirft Amulett 80 und Gold auf den
// Boden.
SILVER_TEST_DATA(items_locked_chest) {
    World w(game_dir);
    w.s.start_in("spires/entrance", -1, 1);
    for (int i = 0; i < 5; ++i) w.s.tick();
    int32_t h = 0;
    for (const auto& kv : w.s.actors())
        if (kv.second.id == "btreasure") h = kv.first;
    check(h != 0, "spires/entrance Zustand 1: Truhe da");
    if (!h) return;
    auto state = [&] { return w.s.vars().object_field(h, GameVars::kObject, GameVars::kObjectState); };
    check(state() == ItemSystem::kChestClosed, fmt("Zustand 14 = zu (%.0f)", state()));
    check(w.items.chest_key(w.s, h) == 64, fmt("verschlossen mit Schlüssel 64 (%.0f)", w.items.chest_key(w.s, h)));
    for (const auto& kv : w.s.actors())
        if (kv.second.enemy) w.s.mutable_actor(kv.first)->dead = true;
    check(!w.items.request_loot(w.s, w.david_handle(), h), "ohne Schlüssel: nicht hinlaufen");
    check(w.david().anim.find("/no.") != std::string::npos, "David schüttelt den Kopf: " + w.david().anim);
    check(!w.sounds.played.empty() && w.sounds.played.back() == std::make_pair(0, 102), "Ton 102 aus Satz 0");
    check(!w.items.loot(w.s, w.david_handle(), h) && state() == ItemSystem::kChestClosed, "bleibt zu");
    w.items.give("david", 64);
    check(w.items.loot(w.s, w.david_handle(), h), "mit Schlüssel offen");
    check(state() == ItemSystem::kChestOpening, "Zustand 11 = klappt auf");
    check(w.items.actor_items(h).size() == 2, "Inhalt fliegt erst, wenn der Deckel offen ist");
    for (int i = 0; i < 100; ++i) w.s.tick();
    check(state() == ItemSystem::kChestOpen, fmt("Zustand 15 = offen (%.0f)", state()));
    check(w.items.actor_items(h).empty(), "Truhe leer");
    check(w.api.fn_175(80) != 0, "Amulett 80 liegt am Boden");
    check(w.api.fn_175(ItemSystem::kGold) != 0, "Gold liegt am Boden");
    check(!w.items.party_has(w.s, 64), "SCRIPT_10 nimmt bei Zustand 11 den Schlüssel aus dem Rucksack");
    check(!w.items.chest_closed(w.s, h), "kein zweites Öffnen");
}

// Karte 3476: eine ungeöffnete Truhe ist nach dem Wiederbetreten noch da, mit Inhalt, eine geöffnete bleibt offen;
// auch über einen Spielstand, der in einem anderen Raum entsteht.
SILVER_TEST_DATA(items_chest_survives_room_change) {
    World w(game_dir);
    w.s.start_in("verdante/davinner");
    auto chests = [](const GameSession& s) {
        std::vector<int32_t> out;
        for (const auto& kv : s.actors())
            if (kv.second.id == "btreasure") out.push_back(kv.first);
        return out;
    };
    for (int i = 0; i < 5; ++i) w.s.tick();
    check(chests(w.s).size() == 1, "davinner: eine Truhe");
    if (chests(w.s).size() != 1) return;
    const int32_t h = chests(w.s)[0];
    w.api.add_item_to_char(h, 40, 0, 0);
    const size_t content = w.items.actor_items(h).size();
    w.s.debug_goto("verdante/davhouse");
    for (int i = 0; i < 20; ++i) w.s.tick();
    check(chests(w.s).empty(), "davhouse: keine Truhe");

    World l(game_dir);
    const std::vector<uint8_t> save = save_session(w.s);
    load_session(l.s, {save.data(), save.size()});
    l.s.debug_goto("verdante/davinner");
    for (int i = 0; i < 20; ++i) l.s.tick();
    check(chests(l.s) == std::vector<int32_t>{h},
          fmt("zurück: dieselbe Truhe, keine zweite (%.0f)", double(chests(l.s).size())));
    check(l.items.actor_items(h).size() == content && l.items.chest_closed(l.s, h), "zu und mit Inhalt");
    check(l.items.loot(l.s, l.david_handle(), h), "öffnen");
    l.s.tick();
    l.s.debug_goto("verdante/davhouse");  // mitten im Aufklappen weg
    l.s.tick();
    l.s.debug_goto("verdante/davinner");
    for (int i = 0; i < 100; ++i) l.s.tick();
    check(l.s.vars().object_field(h, GameVars::kObject, GameVars::kObjectState) == ItemSystem::kChestOpen, "offen");
    check(l.items.actor_items(h).empty() && !l.items.chest_closed(l.s, h), "leer, kein zweites Öffnen");
}

// Kein Raum legt beim zweiten Betreten eine zweite Truhe neben die gemerkte.
SILVER_TEST_DATA(items_no_second_chest_on_revisit) {
    World w(game_dir);
    int rooms = 0;
    for (const LevelZone& z : w.s.levels().zones)
        for (const LevelRoom& r : z.rooms) {
            const std::string name = z.folder + "/" + r.folder;
            auto boxes = [&] {
                int n = 0;
                for (const auto& kv : w.s.actors()) n += kv.second.prefix('b') && !kv.second.dead;
                return n;
            };
            try {
                w.s.start_in(name);
                for (int i = 0; i < 3; ++i) w.s.tick();
                const int first = boxes();
                if (!first || w.s.room().name != name) continue;
                w.s.debug_goto("verdante/davhouse");
                w.s.tick();
                w.s.debug_goto(name);
                for (int i = 0; i < 3; ++i) w.s.tick();
                if (w.s.room().name != name) continue;
                ++rooms;
                check(boxes() == first, name + fmt(": %.0f Truhen, nach dem Zurückkommen %.0f", first, boxes()));
            } catch (const std::exception&) {  // NOLINT(bugprone-empty-catch): nicht ladbare Räume zählen nicht, die
                                               // Mindestzahl prüft unten
            }
        }
    check(rooms >= 20, fmt("Räume mit Truhen geprüft: %.0f", double(rooms)));
}

// Karte 3476: btreasure9 ist unsichtbar (170) und nicht zu öffnen, bis ein Held den Ring der Sicht trägt. Die Skripte
// finden sie unter 0x170009 wieder.
SILVER_TEST_DATA(items_hidden_chest) {
    World w(game_dir);
    check(w.sh.db->item(77) && w.sh.db->item(77)->raw[13] == ItemSystem::kRingOfSight, "Gegenstand 77: Ring der Sicht");
    w.s.start_in("gno/screen7");
    for (int i = 0; i < 5; ++i) w.s.tick();
    const int32_t h = w.api.is_char_handle_in_level(0x170009);
    check(h != 0, "gno/screen7: btreasure9 unter 0x170009");
    if (!h) return;
    check(w.s.hidden(h), "unsichtbar");
    w.api.add_item_to_char(h, 40, 0, 0);
    check(!w.items.chest_closed(w.s, h) && !w.items.loot(w.s, w.david_handle(), h), "nicht anklickbar");
    const int32_t ring = w.items.give("david", 77);
    check(w.items.equip("david", ring), "Ring anlegen");
    w.s.tick();
    check(!w.s.hidden(h) && w.items.chest_closed(w.s, h), "mit Ring sichtbar und zu öffnen");
}

// 104 merkt die angelegte Ausrüstung, 125 legt sie wieder an (gno/teleroom bis rain/rain_loc), auch über einen
// Spielstand dazwischen.
SILVER_TEST_DATA(items_stored_equipment_in_savegame) {
    World w(game_dir);
    w.s.start_in("verdante/davhouse", -1, 2);
    w.sword_and_shield();
    for (const ItemInstance& it : std::vector<ItemInstance>(w.items.state().items)) w.items.equip("david", it.uid);
    w.s.tick();
    check(w.items.equipped("david", EquipSlot::Weapon) != nullptr, "Schwert angelegt");

    w.api.fn_104(w.david_handle());
    w.api.char_remove_magic_and_weapons(w.david_handle());
    check(w.items.equipped("david", EquipSlot::Weapon) == nullptr, "97: abgelegt");
    const std::vector<uint8_t> save = save_session(w.s);

    World l(game_dir);
    load_session(l.s, {save.data(), save.size()});
    check(l.items.equipped("david", EquipSlot::Weapon) == nullptr, "geladen: noch abgelegt");
    l.api.fn_125(l.david_handle());
    check(l.items.equipped("david", EquipSlot::Weapon) != nullptr, "125 nach dem Laden: Schwert wieder angelegt");
}

// Karte 3479: ein zurückgeholter Gefährte hat Stufe, Werte, Lebenspunkte und Ausrüstung wie beim Gehen, über 51/221
// (Finale) und über das Rebellenlager, auch mit einem Spielstand dazwischen.
SILVER_TEST_DATA(items_companion_keeps_stats) {
    auto sekune = [](const GameSession& s) -> const Actor* {
        for (const auto& kv : s.actors())
            if (kv.second.set && kv.second.set->folder == "sekune") return &kv.second;
        return nullptr;
    };
    auto level = [](const GameSession& s, const Actor& a) {
        return s.vars().object_field(a.handle, GameVars::kCharacterStats, 4);
    };
    World w(game_dir);
    w.s.start_in("verdante/davhouse", -1, 2);
    const int32_t h = w.s.add_hero("hsekune");
    const int32_t args[] = {h, 8};
    int32_t result = 0;
    w.s.combat()->script_call(266, args, 2, result);  // set_char_lvl
    w.s.combat()->set_hp(*w.s.mutable_actor(h), 17);
    const int hp_max = w.s.actor(h)->hp_max;
    const int32_t bow = w.items.give("sekune", 16);
    w.items.equip("sekune", bow);
    w.s.tick();

    w.api.create_char_game_history_link(h);  // 51
    w.api.remove_char(h);
    w.s.tick();
    check(!sekune(w.s), "Sekune ist fort");
    w.api.fn_221();
    w.s.tick();
    const Actor* a = sekune(w.s);
    check(a && a->handle != h && a->hero, "221: neu angelegt und in der Gruppe");
    if (!a) return;
    check(level(w.s, *a) == 8, fmt("Stufe 8 (%.0f)", level(w.s, *a)));
    check(a->hp == 17 && a->hp_max == hp_max,
          fmt("17 von %.0f Lebenspunkten (%.0f von %.0f)", hp_max, a->hp, a->hp_max));
    check(w.items.equipped("sekune", EquipSlot::Weapon) != nullptr, "Waffe noch ausgerüstet");

    w.s.camp().chosen({}, {a->handle});  // abgewählt, 258: ins Lager
    w.s.camp().send(-1);
    w.s.set_companions({});
    w.s.debug_goto("verdante/davhouse");
    w.s.tick();
    check(!sekune(w.s), "nicht mehr dabei");
    World l(game_dir);
    const std::vector<uint8_t> save = save_session(w.s);
    load_session(l.s, {save.data(), save.size()});
    for (int visit = 0; visit < 2; ++visit) {
        l.s.debug_goto("haven/h_camptp", 2);
        l.s.tick();
        a = sekune(l.s);
        check(a != nullptr, "wartet im Lager");
        if (!a) return;
        check(level(l.s, *a) == 8 && a->hp == 17 && a->hp_max == hp_max, fmt("Besuch %.0f: Werte da", visit + 1));
        l.s.debug_goto("verdante/davhouse");
        l.s.tick();
    }
    check(l.items.equipped("sekune", EquipSlot::Weapon) != nullptr, "Ausrüstung im Lager behalten");
}

// 141 und 142 (palace): David trägt das Modell von nemdave, die Gruppe verliert ihr Inventar; 65536 macht das Aussehen
// rückgängig.
SILVER_TEST_DATA(items_nemesis_identity) {
    World w(game_dir);
    w.s.start_in("verdante/davhouse", -1, 2);
    w.items.give("david", 16);
    const std::string own = w.s.model_of(w.david());
    w.api.fn_142();
    check(w.items.hero_items("david").empty(), "Inventar leer");
    w.api.fn_141(w.david_handle(), 0xc40000);
    check(w.s.model_of(w.david()) == "chars/nemdave/nemdave.chr", "Modell " + w.s.model_of(w.david()));
    // Davids Animationen laufen auf dem anderen Modell: gleich viele Knoten.
    auto nodes = [&](const std::string& path) {
        const std::vector<uint8_t> f = read_file(w.sh.data->path(path));
        return parse_model({f.data(), f.size()}).nodes.size();
    };
    check(nodes("chars/nemdave/nemdave.chr") == nodes(own), "gleich viele Knoten wie David");
    check(ItemSystem::hero_key(w.david()) == "david", "Rucksack bleibt der von David");
    w.api.fn_141(w.david_handle(), 65536);
    check(w.s.model_of(w.david()) == own, "wieder David");
}

// Story-Gegenstände (Handbuch S. 9: an Türen und im Hintergrund). rain/wiztower Zustand 2: Ausgang 0 ist verschlossen
// (door_key.sct: Zauberhorn 99, Merker 0); der Klick setzt CLICKED_DOOR, Skript 7 bläst das Horn, nimmt es und
// schließt auf.
// rain/adesew02 Zustand 2: mit dem Ventil 98 löst der Klick auf die Klickfläche 18 das Wasser ab und führt weiter nach
// palace/s_throne.
SILVER_TEST_DATA(items_story_at_doors_and_scenery) {
    {
        World w(game_dir);
        w.s.start_in("rain/wiztower", -1, 2);
        w.items.give("david", 99);
        for (int i = 0; i < 30; ++i) w.s.tick();
        check(w.items.exit_locked(w.s, 0) && w.s.exit_blocked(0), "rain/wiztower Ausgang 0 ist verschlossen");
        Vec3 at;
        check(!w.items.unlock_point(w.s, 0, at), "Merker 0: der Klick allein schließt auch mit Horn nicht auf");
        w.s.submit(Command::use_exit(0, true));
        for (int i = 0; i < 900 && w.items.exit_locked(w.s, 0); ++i) w.s.tick();
        check(!w.items.exit_locked(w.s, 0), "nach dem Horn ist die Tür offen");
        check(!w.items.party_has(w.s, 99), "das Skript hat das Horn genommen");
    }
    {
        World w(game_dir);
        w.items.give("david", 98);
        w.s.start_in("rain/adesew02", -1, 2);
        for (int i = 0; i < 30; ++i) w.s.tick();
        w.s.story().click_zone(18);
        bool went = false;
        for (int i = 0; i < 3000 && !went; ++i) {
            if (w.s.dialog().phase() == DialogPhase::Line && i % 40 == 0)
                w.s.submit(Command::simple(Command::Kind::DialogNext));
            w.s.tick();
            went = w.s.room().name == "palace/s_throne";
        }
        check(!w.items.party_has(w.s, 98), "das Ventil ist eingesetzt");
        check(went, "danach weiter nach palace/s_throne (in " + w.s.room().name + ")");
    }
    // gno/screen3: der Klick auf die verschlossene Tür lässt den Wächter sprechen (Skript 12). gno/middle schließt in
    // Variante 1 Ausgang 0 selbst auf, ohne Goldschlüssel.
    {
        World w(game_dir);
        w.s.start_in("gno/screen3", -1, 2);
        for (int i = 0; i < 30; ++i) w.s.tick();
        check(w.s.dialog().phase() != DialogPhase::Line, "gno/screen3 Zustand 2: ohne Klick sagt der Wächter nichts");
        w.s.submit(Command::use_exit(1, true));
        bool guard = false;
        for (int i = 0; i < 200 && !guard; ++i) {
            w.s.tick();
            guard = w.s.dialog().phase() == DialogPhase::Line;
        }
        check(guard, "gno/screen3: Klick auf die verschlossene Tür, der Wächter spricht");
    }
    World w(game_dir);
    w.s.start_in("gno/middle");
    check(w.items.exit_locked(w.s, 0), "gno/middle Ausgang 0: Goldschlüssel");
    w.s.vars().set_scene_field("gno/middle", 4, 1);
    w.s.debug_goto("gno/middle");
    check(!w.items.exit_locked(w.s, 0), "Variante 1: das Raumskript hat aufgeschlossen");
}

// Karte 3295: Überfahrt nach Deadgate. dockside Zustand 5: der Kapitän wartet; wer ihn anspricht und 300 Gold hat,
// fährt mit Ja nach deadgate/shipdock (Gold 300 weniger); ohne Gold sagt er es und bleibt (SCRIPT_20, silver-sct
// dockside).
SILVER_TEST_DATA(items_ferry_to_deadgate) {
    for (int gold : {0, 300}) {
        World w(game_dir);
        w.s.start_in("verdante/dockside", -1, 5);
        if (gold) w.items.give("david", ItemSystem::kGold, gold);
        int32_t captain = 0;
        for (const auto& kv : w.s.actors())
            if (kv.second.id == "ncaptain") captain = kv.second.handle;
        check(captain != 0, "dockside Zustand 5: Kapitän da");
        if (!captain) return;
        w.s.submit(Command::talk(captain));
        bool went = false;
        int answered = 0;
        for (int i = 0; i < 4000 && !went; ++i) {
            const DialogRunner& d = w.s.dialog();
            if (d.phase() == DialogPhase::Question && answered < 1)
                w.s.submit(Command::dialog_answer(true)), ++answered;
            else if (d.phase() == DialogPhase::Line && i % 40 == 0)
                w.s.submit(Command::simple(Command::Kind::DialogNext));
            w.s.tick();
            went = w.s.room().name == "deadgate/shipdock";
        }
        if (gold) {
            check(went, "mit 300 Gold: Überfahrt nach deadgate/shipdock");
            check(w.items.state().gold == 0, "300 Gold bezahlt");
        } else {
            check(!went && w.s.room().name == "verdante/dockside", "ohne Gold: keine Überfahrt");
        }
    }
}

// Welche Figuren halten Bild 0? Nur Truhen (Vorsilbe b). Lerche, Hirsch, Lloyd, Baumgeist haben auch ein Stehen ohne
// Schleifenkennzeichen (belegt am Lauf über alle Figuren), laufen aber wie bisher (Original offen).
SILVER_TEST_DATA(items_stand_without_loop) {
    World w(game_dir);
    CharacterLibrary& lib = w.s.characters();
    check(!lib.get("btreasure").stand_loop, "Truhe: Stehen ohne Schleife");
    for (const char* n : {"nlark", "nstag", "nlloyd", "ntreesprt", "HDAVID", "nimp"})
        check(lib.get(n).stand_loop, std::string(n) + ": Stehen läuft als Schleife");
}

// Schlüssel öffnet Ausgang (door_key.sct): gno/screen3 Ausgang 1 braucht den Silberschlüssel. Der Klick führt den
// Helden ans Schloss, erst dort geht die Tür auf und der Schlüssel ist weg (Exe 0x4fe110, 0x4aa340); durch die Tür
// führt erst der nächste Klick.
SILVER_TEST_DATA(items_key_opens_exit) {
    // Ohne Schlüssel: Ausgang 1 bleibt zu.
    {
        World w(game_dir);
        w.s.start_in("gno/screen3");
        wait_doors(w.s);
        Vec3 at;
        check(w.items.exit_locked(w.s, 1) && w.s.exit_blocked(1), "gno/screen3 Ausgang 1 ist verschlossen");
        check(!w.items.unlock_point(w.s, 1, at), "ohne Schlüssel: bleibt zu");
        w.s.submit(Command::use_exit(1, true));
        for (int t = 0; t < 200; ++t) w.s.tick();
        check(w.s.room().name == "gno/screen3", "Klick auf die verschlossene Tür: kein Raumwechsel");
    }
    // Mit dem Silberschlüssel aus boilintr: das Raumskript fragt beim Betreten create_item(57) (Skript 14) und
    // öffnet die Tür (Skript 11, "Door opened"); der Klick schließt das Schloss aus door_key.sct auf.
    World w(game_dir);
    w.items.give("david", 57);
    w.s.start_in("gno/screen3");
    const RoomExit* e = w.s.room().exit(1);
    check(e && !e->target.empty(), "gno/screen3 hat Ausgang 1 mit Ziel");
    if (!e) return;
    const std::string target = e->target;      // e gehört zum Raum und ist nach dem Wechsel ungültig
    for (int t = 0; t < 120; ++t) w.s.tick();  // Szene mit dem Wächter (Dialog gilt ohne Oberfläche als beendet)
    const std::string before = w.s.room().name;
    Vec3 lock;
    check(w.items.unlock_point(w.s, 1, lock) && lock.x == 238 && lock.y == 625 && lock.z == 5701,
          "Schloss bei 238/625/5701 (door_key.sct)");
    w.s.submit(Command::use_exit(1, true));
    w.s.tick();
    check(w.items.exit_locked(w.s, 1) && w.david().pending_unlock == 1 && w.david().moving(),
          "nach dem Klick noch verschlossen, David ist unterwegs");
    const std::vector<uint8_t> walking = save_session(w.s);
    int t = 0;
    for (; t < 600 && w.items.exit_locked(w.s, 1); ++t) w.s.tick();
    check(!w.items.exit_locked(w.s, 1) && !w.s.exit_blocked(1), fmt("am Schloss aufgeschlossen nach %.0f Takten", t));
    check(dist_xz(w.david().position, lock) < 40,
          fmt("David steht am Schloss (%.0f)", dist_xz(w.david().position, lock)));
    check(!w.items.party_has(w.s, 57), "der Schlüssel ist verbraucht");
    check(std::count(w.sounds.played.begin(), w.sounds.played.end(), std::make_pair(0, 227)) == 1, "Ton 227");
    for (int i = 0; i < 200; ++i) w.s.tick();
    check(w.s.room().name == before, "der Klick, der aufschließt, führt nicht durch");
    w.s.submit(Command::use_exit(1, true));
    for (t = 0; t < 1200 && w.s.room().name == before; ++t) w.s.tick();
    check(w.s.room().name == target, "durch den aufgeschlossenen Ausgang nach " + target + fmt(" in %.0f Takten", t));

    // Spielstand mitten auf dem Weg ans Schloss: der Auftrag läuft weiter.
    load_session(w.s, {walking.data(), walking.size()});
    check(w.items.exit_locked(w.s, 1) && w.items.party_has(w.s, 57), "geladen: noch zu, Schlüssel da");
    for (t = 0; t < 600 && w.items.exit_locked(w.s, 1); ++t) w.s.tick();
    check(!w.items.exit_locked(w.s, 1), "geladen: David schließt am Ziel auf");

    // Ein anderer Gehbefehl bricht den Auftrag ab.
    World c(game_dir);
    c.items.give("david", 57);
    c.s.start_in("gno/screen3");
    for (int i = 0; i < 120; ++i) c.s.tick();
    const Vec3 from = c.david().position;
    c.s.submit(Command::use_exit(1, true));
    c.s.tick();
    c.s.submit(Command::move_to(from, true));
    for (int i = 0; i < 600; ++i) c.s.tick();
    check(c.items.exit_locked(c.s, 1) && c.items.party_has(c.s, 57), "umgekehrt: die Tür bleibt zu");
}

// Alle festen Gegenstandsnummern aus allen Raumskripten und Gegnereinträgen sind erzeugbar: Eintrag in item_table,
// Kennung beim Geben, Modell- und Symboldatei, wo eine genannt ist.
// Karte 3295: fn_253 char_unequip_item legt einen ausgerüsteten Gegenstand ab (s_throne wartet danach auf
// !get_char_item_if_equiped).
SILVER_TEST_DATA(items_unequip_fn253) {
    World w(game_dir);
    w.s.start_in("gno/boilarea");
    const int32_t uid = w.items.give("david", 16, 1, true);
    check(w.items.state().find(uid)->equipped && w.api.get_char_item_if_equiped(w.david_handle(), 16) != 0,
          "Kurzschwert ausgerüstet");
    w.api.fn_253(w.david_handle(), uid);
    check(!w.items.state().find(uid)->equipped && w.api.get_char_item_if_equiped(w.david_handle(), 16) == 0,
          "fn_253: abgelegt");
    check(w.items.state().find(uid)->place == ItemPlace::Hero, "bleibt im Rucksack");
}

SILVER_TEST_DATA(items_all_script_numbers) {
    Shared& sh = shared(game_dir);
    World w(game_dir);
    std::map<int, int> nums = sh.db->refs.items;
    for (const EnemyType& e : sh.db->enemies)
        for (const EnemyItem& i : e.items) nums[i.item] += 1;
    int made = 0, with_model = 0, models = 0, in_pie = 0;
    std::string bad;
    for (const auto& kv : nums) {
        const ItemInfo* i = sh.db->item(kv.first);
        if (!i) {
            bad += " " + std::to_string(kv.first);
            continue;
        }
        const int32_t uid = w.items.give("david", kv.first);
        if (uid) ++made;
        if (!i->model.empty()) {
            ++models;
            if (file_exists(sh.data->path(i->model))) ++with_model;
        }
        if (pie_category_of(w.items, kv.first) >= 0) ++in_pie;
    }
    check(bad.empty(), "alle Nummern in item_table" + (bad.empty() ? std::string() : ":" + bad));
    check(made == int(nums.size()), fmt("%.0f von %.0f Nummern erzeugbar", made, double(nums.size())));
    check(with_model == models, fmt("%.0f Modelle genannt, %.0f vorhanden", models, with_model));
    std::printf("     %zu Nummern (Skripte %zu, dazu Gegner), %d im Kreismenü\n", nums.size(), sh.db->refs.items.size(),
                in_pie);
    check(sh.db->refs.items.size() == 102,
          fmt("102 feste Nummern in den Raumskripten (gefunden %.0f)", double(sh.db->refs.items.size())));
}

// Viele Räume mit ItemSystem: keine Ausnahme, Skriptaufrufe der Gruppe Gegenstand bedient; welche Räume Gegenstände
// hinlegen oder Figuren geben.
SILVER_TEST_DATA(items_rooms) {
    World w(game_dir);
    const std::vector<std::string> rooms = list_rooms(*w.sh.data);
    int ok = 0, ground_rooms = 0, actor_rooms = 0;
    std::string sample;
    for (size_t i = 0; i < rooms.size(); i += 4) {
        try {
            w.s.start_in(rooms[i]);
            for (int t = 0; t < 10; ++t) w.s.tick();
            ++ok;
            if (!w.items.ground_items(rooms[i]).empty()) {
                ++ground_rooms;
                if (sample.size() < 200) sample += " " + rooms[i];
            }
            bool act = false;
            for (const auto& kv : w.s.actors()) act = act || !w.items.actor_items(kv.first).empty();
            if (act) ++actor_rooms;
        } catch (const std::exception& e) {
            check(false, rooms[i] + ": " + e.what());
        }
    }
    const size_t n = (rooms.size() + 3) / 4;
    check(ok == int(n), fmt("%.0f von %.0f Räumen je 10 Takte mit Gegenständen ohne Ausnahme", ok, double(n)));
    uint64_t placeholders = 0;
    for (uint32_t f : {6u, 48u, 96u, 97u, 154u, 174u, 175u, 176u, 181u, 182u, 184u, 202u, 229u, 247u, 249u})
        placeholders += w.s.placeholder_counts().count(f) ? w.s.placeholder_counts().at(f) : 0;
    check(placeholders == 0, fmt("Gegenstandsfunktionen nie als Platzhalter (%.0f)", double(placeholders)));
    std::printf("     Räume mit Gegenständen am Boden: %d (%s), mit Gegenständen bei Figuren: %d\n", ground_rooms,
                sample.c_str(), actor_rooms);
    for (const auto& kv : w.items.calls())
        std::printf("     Funktion %u: %llu Aufrufe\n", kv.first, (unsigned long long)kv.second);
}

// Figur mit Gegenständen verschwindet im Raum: sie fallen zu Boden (Beute); Händler: Angebot, Kauf.
SILVER_TEST_DATA(items_actors_trade) {
    World w(game_dir);
    w.s.start_in("verdante/burntedg");
    const Actor* npc = nullptr;
    for (const auto& kv : w.s.actors())
        if (!kv.second.hero) npc = &kv.second;
    check(npc != nullptr, "burntedg: eine Figur neben David");
    if (!npc) return;
    const int32_t h = npc->handle;
    w.api.add_item_to_char(h, 40, 0, 0);  // wie exbarrac: Händler bekommt Apfel, Käse
    w.api.add_item_to_char(h, 43, 0, 0);
    w.api.add_item_to_char(h, 57, 1, 0);  // mit Fallmerker (Bit 0): Beute, die Waren haben keinen
    size_t loot = 0;
    for (const auto& it : w.items.actor_items(h)) loot += it->keep ? 0 : 1;
    TradeRequest r = w.items.trade_request(w.s, h);
    int apple = -1, cheese = -1;
    for (const TradeOffer& o : r.offers) {
        if (o.item == 40) apple = o.price;
        if (o.item == 43) cheese = o.price;
    }
    check(r.valid() && apple >= 0 && cheese >= 0,
          fmt("Händler bietet Apfel und Käse an (%.0f Waren)", double(r.offers.size())));
    check(apple == 5 && cheese == 20, "Preise aus Wort 3: Apfel 5, Käse 20");
    check(!w.items.buy(w.s, h, 40, "david"), "ohne Gold kein Kauf");
    w.api.add_item_to_char(w.david_handle(), ItemSystem::kGold, 0x00190201, 0);  // 25 Gold
    check(w.items.buy(w.s, h, 43, "david"), "Käse gekauft");
    check(w.items.state().gold == 5 && w.items.party_has(w.s, 43), "Gold 25 - 20 = 5, Käse im Rucksack");
    check(w.s.vars().global(global_var("items_bought")) > 0, "Spielvariable items_bought gesetzt");
    check(!w.items.buy(w.s, h, 47, "david"), "nicht angebotene Ware: kein Kauf");
    // Verschwindet die Figur, liegt die Beute an ihrer letzten Lage.
    const Vec3 where = npc->position;
    w.s.tick();
    w.api.remove_char(h);
    w.s.tick();
    w.s.tick();
    const auto ground = w.items.ground_items("verdante/burntedg");
    check(loot > 0 && ground.size() == loot, fmt("Figur entfernt: nur die Beute fällt (%.0f)", double(ground.size())));
    check(!ground.empty() && dist_xz(ground[0]->pos, where) < 1, "an ihrer letzten Lage");
}

// The cart of the trade window: only what the gold covers goes in, nothing is bought before buy().
SILVER_TEST_DATA(items_trade_cart) {
    World w(game_dir);
    w.s.start_in("verdante/burntedg");
    const Actor* npc = nullptr;
    for (const auto& kv : w.s.actors())
        if (!kv.second.hero) npc = &kv.second;
    check(npc != nullptr, "burntedg: a figure besides David");
    if (!npc) return;
    const int32_t h = npc->handle;
    w.api.add_item_to_char(h, 43, 0, 0);                                         // cheese, 20 gold
    w.api.add_item_to_char(w.david_handle(), ItemSystem::kGold, 0x00190201, 0);  // 25 gold
    TradeCart cart;
    cart.open(w.items.trade_request(w.s, h));
    const std::vector<TradeOffer>& offers = cart.request().offers;
    size_t cheese = 0;  // the figure carries goods of its own
    while (cheese < offers.size() && offers[cheese].item != 43) ++cheese;
    check(cart.is_open() && cheese < offers.size(), "open, cheese on offer");
    if (cheese >= offers.size()) return;
    check(!cart.add(offers.size(), w.items), "no such offer");
    check(cart.add(cheese, w.items) && cart.spent(w.items) == 20, "cheese in the cart");
    check(!cart.add(cheese, w.items) && cart.items().size() == 1, "second cheese costs more than the gold left");
    check(cart.take_back() && cart.spent(w.items) == 0 && !cart.take_back(), "taken back once");
    check(cart.add(cheese, w.items), "gold is free again");
    cart.cancel();
    check(!cart.is_open() && cart.items().empty(), "cancel closes and empties");
    check(w.items.state().gold == 25 && !w.items.party_has(w.s, 43), "cancel changes nothing");
    cart.open(w.items.trade_request(w.s, h));
    cart.add(cheese, w.items);  // the same index: nothing was bought in between
    check(cart.buy(w.s, w.items) == 1 && !cart.is_open() && cart.items().empty(), "one bought, then closed");
    check(w.items.state().gold == 5, "gold 25 - 20 = 5");
    const std::string hero = ItemSystem::hero_key(w.david());
    bool in_backpack = false;
    for (const ItemInstance& it : w.items.state().items)
        in_backpack = in_backpack || (it.type == 43 && it.place == ItemPlace::Hero && it.owner == hero);
    check(in_backpack, "cheese in the hero's backpack");
}

// A '$' answer opens the cart for the trade window and ends the dialogue once, whoever closes the window.
SILVER_TEST_DATA(items_dialog_trade) {
    World w(game_dir);
    w.s.start_in("verdante/burntedg");
    DialogRunner& d = w.s.dialog();
    auto reach_trade = [&] {
        d.enter_room("haven/h_orout");
        d.start("B_SELECT", "ALL");
        for (int i = 0; i < 10 && d.phase() == DialogPhase::Line; ++i) {
            w.s.submit(Command::simple(Command::Kind::DialogNext));
            w.s.tick();
        }
        return d.phase() == DialogPhase::Trade;
    };
    auto close_dialog = [&] {
        w.s.submit(Command::simple(Command::Kind::DialogClose));
        w.s.tick();
    };
    DialogTrade trade;
    TradeCart cart;

    check(reach_trade(), "merchant answer reached");
    check(trade.update(w.s, w.items, cart) && !cart.is_open(), "nobody sells: leave at once");
    check(!trade.update(w.s, w.items, cart), "asked to leave only once");
    close_dialog();
    check(!trade.update(w.s, w.items, cart) && !d.active(), "dialogue over");

    int32_t h = 0;
    for (const auto& kv : w.s.actors())
        if (!kv.second.hero && !kv.second.enemy) h = kv.first;
    check(h != 0, "burntedg: a figure besides David");
    if (!h) return;
    w.api.add_item_to_char(h, 43, 0, 0);  // cheese
    w.s.mutable_actor(h)->position = w.david().position;

    check(reach_trade(), "merchant answer again");
    check(!trade.update(w.s, w.items, cart) && cart.is_open() && cart.request().trader == h,
          "cart opened with the nearest figure that has goods");
    check(!trade.update(w.s, w.items, cart) && cart.is_open(), "stays open");
    cart.cancel();  // the red cross or Esc
    check(trade.update(w.s, w.items, cart) && !cart.is_open(), "window closed: leave");
    check(!trade.update(w.s, w.items, cart) && !cart.is_open(), "not opened again before the next tick");
    close_dialog();

    check(reach_trade(), "merchant answer a third time");
    check(!trade.update(w.s, w.items, cart) && cart.is_open(), "opened again");
    close_dialog();  // the autopilot goes on without the window
    check(!trade.update(w.s, w.items, cart) && !cart.is_open(), "the cart is cancelled, nothing to submit");
}

// Oberflächendaten: Kreismenü-Untermenüs, grüner Edelstein, Rucksack, Gold.
SILVER_TEST_DATA(items_view) {
    World w(game_dir);
    w.sword_and_shield();
    w.s.start_in("gno/boilarea");
    const int32_t d = w.david_handle();
    w.items.use(w.s, d, w.api.create_item(16));
    w.items.give("david", 40, 3);
    w.items.give("david", 32);
    w.items.give("david", 57);
    w.items.give("david", 0);
    w.items.give("david", ItemSystem::kGold, 120);
    ui::PartyView v;
    v.heroes.resize(1);
    fill_item_view(w.s, w.items, 0, v);
    const auto& hw = v.items[size_t(ui::PieCategory::HandWeapons)];
    check(hw.size() == 1 && hw[0].equipped && hw[0].icon.sheet == "p_main" && hw[0].icon.frame == 40,
          "Handwaffen: Kurzschwert (p_main 40) mit grünem Edelstein");
    // Info line of a melee weapon (0x4f3be0, 0x496410): its level limit and the damage of its strongest blow.
    check(hw.size() == 1 && hw[0].info_key == "LEVEL" && hw[0].info_value == 1 && hw[0].info_damage == 6,
          fmt("short sword of the start equipment: level %.0f, damage %.0f", hw[0].info_value, hw[0].info_damage));
    const GameData data(game_dir);
    const ui::UiAssets assets(data);
    const ui::UiStrings& texts = assets.strings();
    ui::ItemView weapon = hw.at(0);
    const std::string damage = texts.get("DAMAGE") + " 6";
    check(texts.has("DAMAGE") && ui::InventoryWindow::info_line(weapon, texts) == texts.get("LEVEL") + " 1  " + damage,
          "level and damage in one line, two spaces between");
    weapon.info_key.clear(), weapon.info_value = 0;
    check(ui::InventoryWindow::info_line(weapon, texts) == damage, "weapon without a level limit: only the damage");
    const auto& food = v.items[size_t(ui::PieCategory::Food)];
    check(food.size() == 1 && food[0].count == 3, "Nahrung: Apfel x3");
    check(v.items[size_t(ui::PieCategory::Shields)].size() == 1, "Schilde: Holzschild");
    check(v.items[size_t(ui::PieCategory::MagicOrbs)].size() == 1 &&
              v.items[size_t(ui::PieCategory::MagicOrbs)][0].level == 1,
          "Kugeln: Feuerkugel Stufe 1");
    check(v.potions.size() == 1 && v.keys.size() == 1, "Rucksack: ein Trank, ein Schlüssel");
    check(v.gold == 120, "Gold 120");
    check(v.inventory.size() == 6, fmt("Inventar: %.0f Arten", double(v.inventory.size())));
    w.items.use(w.s, d, w.api.create_item(0));
    fill_item_view(w.s, w.items, 0, v);
    check(v.heroes[0].orb == 0, "Feuerkugel ausgerüstet: Kugel am Porträt");
}

// Inventar: zehn Spalten wie die Untermenüs des Originals (Exe 0x4f1d60, 0x5120c0), darin ohne Lücken nach Platz.
SILVER_TEST_DATA(items_inventory_columns) {
    Shared& sh = shared(game_dir);
    // je Spalte ein Vertreter: Feuerkugel, Kurzbogen, Eisstab, Teddy, Holzschild, Kurzschwert, Berserker,
    // Heiltrank, Apfel, Silberschlüssel (Nummern der item_table)
    const int sample[ui::kInventoryColumns] = {0, 10, 73, 90, 48, 16, 30, 32, 40, 57};
    for (int col = 0; col < ui::kInventoryColumns; ++col) {
        int c = -1, s = -1;
        const bool placed = inventory_place(sh.db->items[size_t(sample[col])], &c, &s);
        check(placed && c == col, fmt("Gegenstand %.0f in Spalte %.0f, nicht %.0f", sample[col], col, c));
    }

    World w(game_dir);
    w.s.start_in("gno/boilarea");
    w.items.give("david", 17);  // Breitschwert vor dem Kurzschwert erworben
    w.items.give("david", 16);
    w.items.give("david", 40, 3);
    w.items.give("david", ItemSystem::kGold, 50);  // Vorrat: im Kasten rechts, nicht in den Spalten
    ui::PartyView v;
    v.heroes.resize(1);
    fill_item_view(w.s, w.items, 0, v);
    const auto cells = ui::InventoryWindow::layout(v.inventory);
    std::map<std::string, ui::InventoryWindow::Cell> at;
    for (size_t i = 0; i < v.inventory.size(); ++i) at[v.inventory[i].name_key] = cells[i];
    check(at.size() == 3 && at["S_SWORD"].x == at["B_SWORD"].x && at["S_SWORD"].y < at["B_SWORD"].y,
          "Schwerter in einer Spalte nach dem Platz der item_table, nicht nach dem Erwerb");
    check(at["APPLE"].y == at["S_SWORD"].y && at["APPLE"].x > at["S_SWORD"].x, "Nahrung beginnt oben, ohne Lücke");
}

// Zustand schreiben und lesen ergibt denselben Zustand; kaputte Daten werfen.
SILVER_TEST_DATA(items_state_roundtrip) {
    World w(game_dir);
    w.sword_and_shield();
    w.s.start_in("gno/screen3");
    const int32_t d = w.david_handle();
    w.items.use(w.s, d, w.api.create_item(16));
    w.api.add_item_to_char(d, 57, 0, 0);
    wait_doors(w.s);
    w.items.unlock(w.s, d, 1);
    w.items.give("david", ItemSystem::kGold, 77);
    w.items.give("david", ItemSystem::kQuiver);
    w.items.drop(w.s, w.items.give("david", 41, 2), w.david().position);
    w.items.use(w.s, d, w.items.give("david", 35));
    for (int t = 0; t < 5; ++t) w.s.tick();
    std::vector<uint8_t> bytes;
    w.items.state().write(bytes);
    const ItemsState back = ItemsState::read({bytes.data(), bytes.size()});
    check(back == w.items.state(), fmt("schreiben/lesen gleich (%.0f Byte)", double(bytes.size())));
    check(back.hash() == w.items.state().hash(), "Prüfsumme gleich");
    check(back.gold == 77 && back.ammo.at("Arrows") == 15 && back.unlocked.size() == 1 && back.effects.size() == 1,
          "Gold, Pfeile, aufgeschlossene Tür, Trankwirkung erhalten");
    // In ein frisches System laden: David hat das Schwert wieder in der Hand.
    World w2(game_dir);
    w2.s.start_in("gno/screen3");
    w2.items.set_state(back);
    check(w2.items.in_hand("david") && w2.items.in_hand("david")->type == 16,
          "geladener Zustand: Kurzschwert in der Hand");
    check(!w2.s.exit_blocked(1) || !w2.items.exit_locked(w2.s, 1), "geladener Zustand: Tür offen");
    bool threw = false;
    try {
        std::vector<uint8_t> broken(bytes.begin(), bytes.begin() + long(bytes.size() / 2));
        ItemsState::read({broken.data(), broken.size()});
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "abgeschnittene Daten werfen");
}

// Ausrüstung im Kampf (docs/module-kampf.md): für Helden ist der Rucksack die Quelle. Nicht ausgerüstet kämpft David
// mit den Fäusten, nach dem Ausrüsten im Kreismenü mit Kurzschwert und Holzschild; Schaden am Schild landet in der
// Stärke des Gegenstands im Rucksack.
SILVER_TEST_DATA(items_combat_equipment) {
    World w(game_dir);
    w.sword_and_shield();
    w.s.start_in("gno/boilarea", 0);
    w.s.tick();
    const CombatSystem* cs = w.s.combat();
    const int32_t d = w.david_handle();
    const float fist = cs->melee_reach(d);
    check(
        cs->fighter(d)->weapon == -1 && cs->fighter(d)->shield == -1 && w.david().shield_max == 0,
        fmt("Rucksack ohne Ausrüstung: keine Waffe im Kampf (Reichweite %.0f, Grundwaffe aus fn_84 gilt nicht)", fist));
    int32_t sword = 0, shield = 0;
    for (const ItemInstance* it : w.items.hero_items("david")) {
        if (it->type == 16) sword = it->uid;
        if (it->type == 48) shield = it->uid;
    }
    check(w.items.equip("david", sword) && w.items.equip("david", shield), "Kurzschwert und Holzschild ausgerüstet");
    w.s.tick();
    const ItemInfo* sh = w.items.info(48);
    check(cs->fighter(d)->weapon == 16 && cs->melee_reach(d) > fist,
          fmt("Kampf folgt dem Rucksack: Kurzschwert, Reichweite %.0f", cs->melee_reach(d)));
    check(cs->fighter(d)->shield == 48 && sh && w.david().shield_max == std::max(1, sh->value_a) &&
              w.david().shield == w.david().shield_max,
          fmt("Holzschild: Stärke %.0f von %.0f", w.david().shield, w.david().shield_max));
    // Stärke im Rucksack gesenkt (wie nach Treffern): der Kampf übernimmt sie im nächsten Takt.
    for (ItemInstance& it : w.items.state().items)
        if (it.uid == shield) it.strength = 7;
    w.s.tick();
    check(w.david().shield == 7, fmt("Schildstärke aus dem Rucksack: %.0f", w.david().shield));
    w.items.unequip(sword);
    w.s.tick();
    check(cs->fighter(d)->weapon == -1, "Schwert abgelegt: wieder ohne Waffe");
}

namespace {
// Gegner in Blickrichtung des Helden, hält still (fn_1(x, -1)); Arena wie in test_combat.cpp.
int32_t spawn_still_enemy(World& w, float dist) {
    CombatSystem* cs = w.s.combat();
    const Actor& d = w.david();
    const float r = d.yaw * 3.14159265f / 180.0f;
    const int32_t g = cs->spawn_enemy(156, 0, d.position + Vec3{std::sin(r) * dist, 0, std::cos(r) * dist}, 0);
    int32_t res = 0;
    const int32_t args[] = {g, -1};
    cs->script_call(1, args, 2, res);
    return g;
}
}  // namespace

// Karte 3294: ein Schuss kostet Munition der Gruppe, bei leerem Köcher wechselt der Held die Fernwaffe, der Schuss
// fällt aus.
SILVER_TEST_DATA(items_ranged_ammo) {
    World w(game_dir);
    w.sword_and_shield();
    w.s.start_in("gno/boilarea", 0);
    w.s.tick();
    check(std::string(ItemSystem::ammo_kind_of(10)) == "Arrows" &&
              std::string(ItemSystem::ammo_kind_of(14)) == "Fire" &&
              std::string(ItemSystem::ammo_kind_of(9)) == "Knives" && *ItemSystem::ammo_kind_of(8) == 0,
          "Munitionsart je Waffe (Bogen Pfeile, Feuerbogen Feuer, Messer, Schleuder unbegrenzt)");
    const int32_t g = spawn_still_enemy(w, 700);
    const int32_t bow = w.items.give("david", 10, 1, true);
    w.items.state().ammo["Arrows"] = 2;
    w.s.tick();
    CombatSystem* cs = w.s.combat();
    check(cs->fighter(w.david_handle())->ranged == 10, "Kurzbogen ausgerüstet, im Kampf angekommen");
    int swings = 0;
    for (int shot = 0; shot < 3; ++shot) {
        const size_t before = cs->events().size();
        w.s.submit(Command::act(Command::Action::Ranged, g));
        for (int i = 0; i < 90; ++i) w.s.tick();
        for (size_t k = before; k < cs->events().size(); ++k)
            if (cs->events()[k].kind == CombatEvent::Swing && cs->events()[k].attacker == w.david_handle()) ++swings;
    }
    check(swings == 2 && w.items.ammo("Arrows") == 0,
          fmt("zwei Pfeile, zwei Schüsse (%.0f Schüsse, %.0f Pfeile übrig)", swings, w.items.ammo("Arrows")));
    (void)bow;
}

// Karte 3294: ein ausgerüsteter, geladener Spezialangriff löst über Action::Special den Angriffssatz 0x30014 + Nummer
// aus und entlädt sich.
SILVER_TEST_DATA(items_special_attack) {
    World w(game_dir);
    w.sword_and_shield();
    w.s.start_in("gno/boilarea", 0);
    w.s.tick();
    const int32_t g = spawn_still_enemy(w, 150);
    const int32_t sp = w.items.give("david", 24, 1, true);  // Netz des Todes, Bit 0x100: Satz flash (0x30014)
    check(w.items.equip("david", sp), "Spezialangriff ausgerüstet");
    w.s.tick();
    CombatSystem* cs = w.s.combat();
    check(w.items.special_code(w.s, w.david()) == 0x30014, "Code 0x30014 für Netz des Todes");
    w.items.state().find(sp)->charge = 40;
    check(w.items.special_code(w.s, w.david()) == 0, "nicht geladen: kein Code");
    w.items.state().find(sp)->charge = 100;
    w.s.submit(Command::act(Command::Action::Special, g));
    bool special = false;
    for (int i = 0; i < 120 && !special; ++i) {
        w.s.tick();
        special = cs->fighter(w.david_handle())->code == 0x30014;
    }
    check(special, "Angriffssatz flash läuft");
    check(w.items.state().find(sp)->charge == 0, "Spezialangriff entladen");
    for (int i = 0; i < 400; ++i) w.s.tick();
    check(w.items.state().find(sp)->charge > 0, "lädt sich wieder auf");
}

// Karte 3294: F5 bis F8 setzen die Schüsse der gewählten Helden (1, 3, 5, unbegrenzt).
SILVER_TEST_DATA(items_auto_shots_keys) {
    World w(game_dir);
    w.s.start_in("gno/boilarea", 0);
    w.s.tick();
    const int32_t d = w.david_handle();
    CombatSystem* cs = w.s.combat();
    check(cs->fighter(d)->auto_shots == -1, "Vorgabe unbegrenzt");
    const int expect[] = {1, 3, 5, -1};
    for (int k = 0; k < 4; ++k) {
        w.s.submit(Command::set_shots(expect[k]));
        w.s.tick();
        check(cs->fighter(d)->auto_shots == expect[k], fmt("F%.0f: %.0f Schüsse", 5 + k, expect[k]));
    }
}

// The ring menu shows the limit set with F5 to F8 (exe hero + 0x39c, 0x4f28a0), not the shots a companion has left.
SILVER_TEST_DATA(items_shot_limit_shown) {
    World w(game_dir);
    w.items.new_game();
    w.s.start_in("gno/boilarea", -1, 2);
    const int32_t jug = w.s.add_hero("hjug");
    w.items.equip("jug", w.items.give("jug", 10));
    w.items.give("jug", ItemSystem::kQuiver, 1);
    w.s.tick();
    CombatSystem* cs = w.s.combat();
    int at = -1;
    for (size_t i = 0; i < w.s.party().size(); ++i)
        if (w.s.party()[i].handle == jug) at = int(i);
    check(at > 0 && cs->fighter(jug)->ranged == 10, "Jug follows with a bow");
    if (at <= 0) return;
    w.s.submit(Command::simple(Command::Kind::SelectAll));
    w.s.submit(Command::set_shots(3));
    w.s.tick();
    const auto shown = [&] {
        ui::PartyView v;
        v.heroes.resize(w.s.party().size());
        fill_item_view(w.s, w.items, at, v);
        return v.heroes[size_t(at)].shots;
    };
    check(shown() == 3 && cs->fighter(jug)->auto_shots == 3, "limit 3, all three left");
    const int32_t foe = cs->spawn_enemy(1, 0, w.s.actor(jug)->position + Vec3{0, 0, 600}, 0);
    for (int i = 0; i < 900 && cs->fighter(jug)->auto_shots == 3; ++i) {
        cs->heal(jug, 1000);
        w.s.tick();
    }
    check(cs->fighter(jug)->auto_shots < 3, "he fired on his own");
    check(shown() == 3, fmt("the menu still shows 3, got %.0f", shown()));
    cs->attack(jug, foe, int(Command::Action::Slash));
    check(cs->fighter(jug)->auto_shots == 3, "an order starts the count again (exe 0x499600)");
}

// LYCAN (item 80, the only one of type 16) sets the state 0x10000000 of the original: 0x50f570 puts it on and takes
// everything else off, 0x4d2470 drains it, 0x513d70 ends it. Meanwhile the hero can only eat (0x4f2070).
SILVER_TEST_DATA(items_amulet_food_only) {
    World w(game_dir);
    w.sword_and_shield();
    w.s.start_in("gno/boilarea", -1, 2);
    const int32_t d = w.david_handle();
    const ItemInfo* info = w.items.info(ItemSystem::kLycanAmulet);
    check(info && info->type == 16 && std::fabs(info->drain_per_tick - 0.0004f) < 1e-7f &&
              std::fabs(info->charge_per_tick * 18000 - 1) < 1e-4f,
          "item table: empty after 2500 ticks, full after 18000");
    const int32_t sword = w.items.hero_items("david")[0]->uid;
    w.items.use(w.s, d, sword);
    const int32_t bow = w.items.give("david", 10);
    w.items.equip("david", bow);
    const int32_t apple = w.items.give("david", 40, 2);
    const int32_t potion = w.items.give("david", 32);
    const int32_t amulet = w.items.give("david", ItemSystem::kLycanAmulet);
    const auto view = [&] {
        ui::PartyView v;
        v.heroes.resize(1);
        fill_item_view(w.s, w.items, 0, v);
        return v;
    };
    const auto magic = [&] { return view().items[size_t(ui::PieCategory::MagicItems)]; };
    check(magic().size() == 1 && magic()[0].available && !view().food_only, "charged: usable, a magic item");

    w.items.state().find(amulet)->charge = 99;
    check(!magic()[0].available && !w.items.use(w.s, d, amulet), "not fully charged: refused");
    w.items.state().find(amulet)->charge = 100;
    check(w.items.use(w.s, d, amulet) && w.items.transformed("david"), "put on: transformed");
    check(!w.items.state().find(sword)->equipped && !w.items.state().find(bow)->equipped, "everything else comes off");

    const ui::PartyView v = view();
    bool only_food = v.food_only && v.potions.size() == 1 && !v.potions[0].available;
    for (int c = 0; c < ui::kPieCategories; ++c)
        for (const ui::ItemView& it : v.items[size_t(c)])
            only_food = only_food && it.available == (ui::PieCategory(c) == ui::PieCategory::Food);
    check(only_food, "the menu offers nothing but food");
    check(!w.items.use(w.s, d, sword) && !w.items.use(w.s, d, potion) && !w.items.use(w.s, d, amulet),
          "sword, potion and taking it off: refused");
    check(w.items.use(w.s, d, apple), "food works");
    const int shots = w.s.combat()->fighter(d)->shot_limit;
    w.s.submit(Command::set_shots(5));
    w.s.tick();
    check(w.s.combat()->fighter(d)->shot_limit == shots, "F5 to F8 do nothing");

    int ticks = 1;
    for (; ticks < 4000 && w.items.transformed("david"); ++ticks) w.s.tick();
    check(ticks >= 2475 && ticks <= 2525, fmt("over after %.0f ticks", ticks));
    check(view().food_only && !w.items.use(w.s, d, sword), "still a wolf until he has turned back");
    for (int i = 0; i < 300 && w.items.hero_transformed(w.s, w.david()); ++i) w.s.tick();
    check(!view().food_only && w.items.use(w.s, d, sword), "then everything works again");
    check(!w.items.use(w.s, d, amulet), "the amulet has to charge first");
    for (int i = 0; i < 400; ++i) w.s.tick();
    const int charge = w.items.state().find(amulet)->charge;
    check(charge >= 2 && charge <= 4, fmt("400 ticks later at %.0f percent", charge));
}

// Blaue Kugeln: der Maim (chartemp.sct, zwei Kugeln mit Fallmerker) lässt sie beim Tod fallen, aufheben füllt die
// Magie; die Waffe des Grunts hat keinen Fallmerker und bleibt weg.
SILVER_TEST_DATA(items_enemy_orbs) {
    World w(game_dir);
    w.sword_and_shield();
    w.s.start_in("gno/boilarea", 0);
    w.s.tick();
    CombatSystem* cs = w.s.combat();
    int32_t maim = -1;
    for (int32_t t = 0; t < 216 && maim < 0; ++t)
        if (cs->enemy_character(t) == "fmaim") maim = t;
    check(maim >= 0, "Gegnertyp fmaim");

    auto die = [&w](int32_t enemy) {
        w.api.kill_char(enemy);
        w.s.tick();
        w.s.tick();
    };
    die(spawn_still_enemy(w, 150));  // fsgrunt: Schwert ohne Fallmerker
    check(w.items.ground_items("gno/boilarea").empty(), "Grunt lässt nichts fallen");

    const Actor& d = w.david();
    const float r = d.yaw * 3.14159265f / 180.0f;
    const int32_t g = cs->spawn_enemy(maim, 0, d.position + Vec3{std::sin(r) * 150, 0, std::cos(r) * 150}, 0);
    w.s.tick();
    check(w.items.ground_items("gno/boilarea").empty(), "solange er lebt, liegt nichts");
    die(g);
    const std::vector<const ItemInstance*> ground = w.items.ground_items("gno/boilarea");
    check(ground.size() == 1 && ground[0]->type == ItemSystem::kMagicOrb && ground[0]->count == 2,
          fmt("zwei blaue Kugeln liegen sofort beim Tod (%.0f Stapel)", double(ground.size())));
    if (ground.empty()) return;
    Actor* hero = w.s.actor_mut(w.david_handle());
    hero->mp_max = 100;
    hero->mp = 5;
    const bool taken = w.items.pick_up(w.s, hero->handle, ground[0]->uid);
    check(taken && hero->mp > 5, fmt("aufgehoben: Magie %.0f", double(hero->mp)));
}

namespace {

// Kills every living foe of the room, notes who carried which loot and returns how many died.
int kill_wave(World& w, std::string& order, int killed) {
    std::vector<int32_t> alive;
    for (const auto& kv : w.s.actors())
        if (kv.second.enemy && !kv.second.dead) alive.push_back(kv.first);
    for (const int32_t h : alive) {
        for (const ItemInstance* it : w.items.actor_items(h))
            if (!it->keep) order += std::to_string(killed) + ":" + std::to_string(it->type) + " ";
        w.api.kill_char(h);
        ++killed;
    }
    return int(alive.size());
}

}  // namespace

// Loot of the enemy generators (command 10, card 4093): the script of rain/btmstair starts one with three waves of two
// enemies and the list bread (42), cheese (43), vegetables (41). Each item goes to one enemy and drops when it dies.
SILVER_TEST_DATA(items_generator_loot) {
    const int loot[] = {42, 43, 41};
    std::set<std::string> orders;
    for (int seed = 1; seed <= 4; ++seed) {
        World w(game_dir);
        w.s.set_seed(uint32_t(seed));
        w.s.start_in("rain/btmstair", -1, 1);
        std::map<int, int> before, after;
        auto count = [&w](std::map<int, int>& m) {
            for (const ItemInstance* it : w.items.ground_items("rain/btmstair")) m[it->type] += it->count;
        };
        count(before);
        std::string order;
        int killed = 0;
        for (int i = 0; i < 3000; ++i) {
            w.s.tick();
            killed += kill_wave(w, order, killed);
        }
        count(after);
        check(killed == 6, fmt("three waves of two enemies (%.0f)", killed));
        for (const int type : loot)
            check(after[type] - before[type] == 1,
                  fmt("seed %.0f: item %.0f dropped %.0f times", seed, type, after[type] - before[type]));
        orders.insert(order);
    }
    check(orders.size() > 1, fmt("the seed decides who carries what (%.0f orders)", double(orders.size())));
}

// Entfärben wie das Original (0x49e760): die Skala endet an der hellsten Farbe der Raumpalette, nicht bei Weiß.
SILVER_TEST(items_inventory_grey_scale) {
    using silver::ui::InventoryWindow;
    check(InventoryWindow::grey_index(0, 765) == 1 && InventoryWindow::grey_index(765, 765) == 15,
          "Schwarz Index 1, Weiß Index 15");
    check(InventoryWindow::grey_index(645, 765) == 13 && InventoryWindow::grey_index(645, 645) == 15,
          "dunkle Raumpalette: dasselbe Grau wird heller");
    check(InventoryWindow::grey_index(765, 645) == 15, "heller als die Raumpalette bleibt 15");
}

// Sounds of the inventory (exe 0x4f4810, 0x4eaa30): open, each new item once, close.
SILVER_TEST_DATA(items_inventory_sounds) {
    using ui::MenuSound;
    const GameData data(game_dir);
    const ui::UiAssets assets(data);
    ui::PartyView party;
    party.heroes.resize(1);
    party.map = true;
    party.inventory.resize(2);
    party.inventory[0].column = 0, party.inventory[1].column = 5;
    const auto cells = ui::InventoryWindow::layout(party.inventory);

    ui::PieMenu pie(assets);
    pie.open(300, 200);
    pie.enter(ui::PieCategory::Backpack);
    int dx = 0, dy = 0;
    ui::PieMenu::slot_offset(int(ui::BackpackEntry::Inventory), ui::PieMenu::kSlotRadius, &dx, &dy);
    ui::UiInput on_inventory;
    on_inventory.mouse_x = 300 + dx, on_inventory.mouse_y = 200 + dy, on_inventory.left_pressed = true;
    const ui::PieAction opened = pie.update(on_inventory, party);
    check(opened.kind == ui::PieAction::OpenInventory && opened.sound == MenuSound::None,
          "the ring menu leaves the sound of opening to the inventory");

    ui::InventoryWindow window(assets);
    std::vector<MenuSound> heard{ui::InventoryWindow::kOpenSound};
    enum class Click { None, Left, Right };
    const auto update = [&](int x, int y, Click button = Click::None) {
        ui::UiInput in;
        in.mouse_x = x, in.mouse_y = y, in.left_pressed = button == Click::Left,
        in.right_pressed = button == Click::Right;
        const ui::InventoryAction a = window.update(in, party);
        if (a.sound != MenuSound::None) heard.push_back(a.sound);
        return a.kind;
    };
    update(cells[0].x, cells[0].y);
    update(cells[0].x + 2, cells[0].y + 2);  // inside the same item
    update(cells[1].x, cells[1].y);
    update(cells[1].x, cells[1].y);
    update(cells[1].x, cells[1].y, Click::Right);
    check(heard == std::vector<MenuSound>{MenuSound::Open, MenuSound::Move, MenuSound::Move, MenuSound::Back},
          "open, two items, close: 0x60, 0x62, 0x62, 0x61");

    heard.clear();
    update(320, 400);  // between the items
    check(heard.empty(), "no item, no sound");
    update(cells[1].x, cells[1].y);
    check(heard == std::vector<MenuSound>{MenuSound::Move}, "back on the item after leaving it: sounds again");

    heard.clear();
    check(update(100, 40, Click::Left) == ui::InventoryAction::CycleHero && heard.empty(), "a single hero: silent");
    party.heroes.resize(2);
    update(100, 40, Click::Left);
    check(heard == std::vector<MenuSound>{MenuSound::Open}, "next hero: 0x60");

    heard.clear();
    update(565, 23);
    update(565, 23, Click::Left);
    check(heard == std::vector<MenuSound>{MenuSound::Move, MenuSound::Back}, "map: 0x62 on it, 0x61 when it opens");
}
