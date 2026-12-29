#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "core/vec3.h"
#include "game/items_data.h"
#include "game/items_state.h"
#include "game/sinks.h"

namespace silver {
struct GameDatabase;
struct ItemInfo;
}  // namespace silver

namespace silver::game {

struct Actor;

// Ein Angebot im Handelsfenster (Handbuch S. 16: Preis über dem Gegenstand, unten rechts die Zahl, die die Gruppe
// schon hat).
struct TradeOffer {
    int item = -1;  // Gegenstandsnummer
    int price = 0;  // Gold, aus item_table Wort 3 (vermutet, siehe ItemSystem::price)
    int stock = 1;  // Menge beim Händler
    int owned = 0;  // so viele trägt die Gruppe
};

// Anfrage des Dialogs an das Handelsfenster ($ in den Antworten, docs/module-oberflaeche.md). Die Waren eines
// Händlers sind die Gegenstände, die das Raumskript der Händlerfigur mit add_item_to_char gibt (belegt:
// exbarrac gibt NVILOWFAT Apfel, Gemüse, Brot, Käse, später Hähnchenkeule, Kuchen, Pastete, Ratte).
struct TradeRequest {
    int32_t trader = 0;     // Kennung der Händlerfigur
    std::string trader_id;  // "NVILOWFAT"
    std::vector<TradeOffer> offers;
    int gold = 0;  // Gold der Gruppe
    bool valid() const { return trader != 0 && !offers.empty(); }
};

// Gegenstände der Spiellogik: setzt die Skriptfunktionen der Gruppe Gegenstand um, führt Rucksack und Ausrüstung je
// Held, Gegenstände im Raum, Gold, Munition, Schlösser und Handel. Deterministisch und ohne Fenster: Zufall gibt es
// keinen, Zeit nur in Takten der Session. Die Oberfläche (app/game_items_ui) liest den Zustand und ruft die
// Handlungen. Bedeutung der Skriptfunktionen und jede Annahme: docs/module-gegenstaende.md.
class ItemSystem : public ItemSink {
public:
    // Kennungen für die Skripte: kItemBase + n (frei gewählt, zwischen NullApi::kHandleBase 0x00a00000 und den
    // Figuren 0x00c00000).
    static constexpr int32_t kItemBase = 0x00b00000;
    // Besondere Gegenstandsnummern (weapons.sct, belegt über Namen und Texte).
    static constexpr int kGold = 85;         // moneybag "GOLD"
    static constexpr int kQuiver = 108;      // quiver "ARROWS"
    static constexpr int kFireQuiver = 109;  // quiverb "FIRE_ARR"
    static constexpr int kMagicOrb = 83;     // borb "MAGICORB": blaue Kugel, füllt Magie (Handbuch S. 13)
    // Reichweite beim Aufheben (Einheiten in x/z, eigene Wahl: David ist 231 hoch, ein Schritt 228).
    static constexpr float kPickupReach = 110.0f;
    // Anzeige des aufgehobenen Gegenstands oben rechts (Takte, eigene Wahl; fn_249 nennt 100).
    static constexpr int kPickedUpTicks = 100;

    ItemSystem(const GameDatabase& db, ItemsData data);

    // ---- ItemSink ----
    bool item_call(GameSession& s, const GameApiImpl& api, uint32_t function, const int32_t* args, size_t argc,
                   int32_t& result) override;
    void tick(GameSession& s) override;
    bool order(GameSession& s, int32_t hero, const Command& c) override;
    void hand_over(const std::string& from, const std::string& to) override;
    void enemy_created(const GameSession& s, int32_t actor, int32_t enemy_type) override;
    int32_t spawn_ground_item(GameSession& s, const std::string& model_name, const Vec3& pos) override;
    int special_code(const GameSession& s, const Actor& hero) const override;
    void special_fired(GameSession& s, const Actor& hero) override;
    bool consume_shot(GameSession& s, const Actor& hero, int ranged_item) override;
    // Munitionsart einer Fern- oder Wurfwaffe ("Arrows", "Fire", "Knives", "Axes", "Bombs"), leer = unbegrenzt
    // (Schleuder, Glaive). Zuordnung nach den Namen der Gegenstände und der Munitionstabelle (ammo_list_p).
    static const char* ammo_kind_of(int type);
    void lock_doors(GameVars& vars) const override;
    bool exit_locked(const GameSession& s, int exit) const override;
    bool save_state(std::vector<uint8_t>& out) const override {
        state_.write(out);
        return true;
    }
    void check_state(ByteView in) const override { (void)ItemsState::read(in); }
    void load_state(ByteView in) override { state_ = ItemsState::read(in); }
    // Kampf: für Helden der Gruppe ist der Rucksack die Quelle der Ausrüstung (Waffe, Fernwaffe, Schild mit Stärke).
    bool hero_equipment(const GameSession& s, const Actor& hero, HeroEquipment& out) const override;
    void shield_worn(GameSession& s, const Actor& hero, int strength) override;
    bool actor_orb(int32_t actor, int& orb, int& level) const override;
    bool hero_transformed(const GameSession& s, const Actor& hero) const override;
    bool hero_changing(const GameSession& s, const Actor& hero) const override;
    void hero_falls(GameSession& s, Actor& hero) override;
    WeaponCharge weapon_charge(const GameSession& s, const Actor& hero) const override;
    void shot_charge(GameSession& s, const Actor& hero, int item, ShotCharge what) override;

    const GameDatabase& db() const { return db_; }
    const ItemsData& data() const { return data_; }
    ItemsState& state() { return state_; }
    const ItemsState& state() const { return state_; }
    void set_state(const ItemsState& st) { state_ = st; }

    // Neues Spiel: leerer Zustand. Kurzschwert und Holzschild holt David aus der Truhe in verdante/davinner
    // (global_inventory_p, docs/module-gegenstaende.md).
    void new_game();

    // ---- Abfragen ----
    const ItemInfo* info(int type) const;
    static std::string hero_key(const Actor& a);            // Ordner der Figur ("david")
    static std::string hero_key_of(const std::string& id);  // aus einer Kennung wie "HDAVID", "hsekune"
    // Platz, an dem ein Gegenstand ausgerüstet wird; Count = nicht ausrüstbar (Nahrung, Tränke, Schlüssel, Story).
    EquipSlot slot_of(int type) const;
    bool two_handed(int type) const;  // Wort 5 = 2 (vermutet, Handbuch S. 11)
    std::vector<const ItemInstance*> hero_items(const std::string& hero) const;
    std::vector<const ItemInstance*> party_items(const GameSession& s) const;  // alle Helden der Gruppe
    std::vector<const ItemInstance*> actor_items(int32_t actor) const;
    std::vector<const ItemInstance*> ground_items(const std::string& room) const;
    const ItemInstance* equipped(const std::string& hero, EquipSlot slot) const;
    // LYCAN, the only item of type 16: putting it on takes off everything else and turns the hero into a werewolf until
    // the charge is used up (exe 0x50f570, 0x510380). Meanwhile he can only eat. docs/module-gegenstaende.md.
    static constexpr int kLycanAmulet = 80;
    bool transformed(const std::string& hero) const;  // wears it; hero_transformed: until he is a human again
    bool ready(const ItemInstance& it) const;         // charged enough to be put on
    // The scroll of the golem: read, not worn (magic_items.h). A second one raises the level of the first.
    static constexpr int kGolemScroll = 79;
    static constexpr int kMagicWeaponType = 7;                      // 73 to 75 and the hammer 100 (item type)
    static constexpr int kRingType = 12;                            // rings 76 to 78 (item type)
    static constexpr int kChargedSound = 0xb8, kChargedTicks = 80;  // golem or amulet full again
    static constexpr int kWolfEatsSound = 0x58;
    // Was der Held in der Hand hat: die zuletzt gezogene Waffe (Handwaffe, Fernwaffe oder Kugel), sonst die Handwaffe.
    const ItemInstance* in_hand(const std::string& hero) const;
    bool party_has(const GameSession& s, int type) const;
    int party_count(const GameSession& s, int type) const;
    // Preis in Gold: item_table Wort 3. Vermutet: Nahrung 5 bis 50 heilt genau das Vierfache (Wort 20: 20 bis
    // 200), Tränke 50 bis 200, Schlüssel 800, Story-Gegenstände 10000 (nicht zu kaufen).
    int price(int type) const;
    std::string lock_room_key(const std::string& room, int exit) const;

    // ---- Handlungen (Oberfläche, Skripte, Tests) ----
    // Gibt einem Helden einen Gegenstand (Gold und Köcher landen im Vorrat der Gruppe). Rückgabe: Kennung.
    int32_t give(const std::string& hero, int type, int count = 1, bool equip = false);
    // Gibt einer Figur im Raum einen Gegenstand (Händler, Gegner, Truhen).
    int32_t give_actor(const GameSession& s, int32_t actor, int type, int count, bool equip, bool keep);
    // Kreismenü "benutzen": ausrüsten/ablegen, essen, trinken (Handbuch S. 10, 11, 16). Gehört der Gegenstand einem
    // anderen Helden, wechselt er zum Helden (Tausch). false, wenn nichts geschah.
    bool use(GameSession& s, int32_t hero_actor, int32_t uid);
    bool equip(const std::string& hero, int32_t uid);
    bool unequip(int32_t uid);
    bool transfer(int32_t uid, const std::string& to_hero);
    // Legt einen Gegenstand (oder einen vom Stapel) an pos ab. Rückgabe: Kennung des Gegenstands am Boden.
    int32_t drop(GameSession& s, int32_t uid, const Vec3& pos);
    // Sofort aufheben (am Ziel). Spielt die Aufheben-Animation, wenn die Figur eine hat. false, wenn nicht möglich.
    bool pick_up(GameSession& s, int32_t hero_actor, int32_t uid);
    // Aufheben nach Hinlaufen: der Held geht (über einen MoveTo-Befehl der Oberfläche), tick hebt auf, sobald er
    // in kPickupReach ist und steht.
    // Klick auf einen liegenden Gegenstand: das Raumskript sieht ihn als clicked_character.
    void request_pickup(GameSession& s, int32_t hero_actor, int32_t uid);
    int32_t pending_pickup(int32_t hero_actor) const;
    void cancel_pickup(int32_t hero_actor) { pending_.erase(hero_actor); }
    // Truhen (Handbuch S. 9 "Opening chests") sind Figuren mit Vorsilbe b ("btreasure"), denen das Skript Gegenstände
    // gibt. Zustand in object_p+20 wie im Original: 14 zu, 11 klappt auf, 12 wirft aus, 15 offen. Verschlossen:
    // object_p+24 Bit 12, Schlüssel in character_misc_p+0 (spires/entrance). docs/module-gegenstaende.md, "Truhen".
    static constexpr int32_t kChestOpening = 11, kChestSpilling = 12, kChestClosed = 14, kChestOpen = 15;
    static constexpr int32_t kChestLocked = 0x1000;
    static constexpr int32_t kChestLockedSound = 102;  // Satz 0
    static constexpr int32_t kUnlockSound = 227;       // Satz 0, Tür aufgeschlossen (0x4aa340)
    static constexpr int32_t kRingOfSight = 56;        // Wort 13 der item_table
    // Truhe mit Inhalt, die noch niemand geöffnet hat.
    bool chest_closed(const GameSession& s, int32_t chest) const;
    // Schlüssel (Gegenstandsnummer) einer verschlossenen Truhe, -1 ohne Schloss.
    int chest_key(const GameSession& s, int32_t chest) const;
    // Öffnet sofort: die Truhe klappt auf und wirft ihren Inhalt nacheinander vor sich auf den Boden (tick).
    // Verschlossen nur mit dem Schlüssel in der Gruppe und ohne lebende Gegner, sonst schüttelt der Held den Kopf.
    bool loot(GameSession& s, int32_t hero_actor, int32_t chest);
    // Öffnen nach dem Hinlaufen (wie beim Aufheben). false = verschlossen oder schon offen: nicht hinlaufen.
    bool request_loot(GameSession& s, int32_t hero_actor, int32_t chest);
    // Schlösser: Schlüssel des Ausgangs (door_key.sct), nullptr ohne Schloss.
    const DoorKey* lock_of(const GameSession& s, int exit) const;
    // unlock_point: die Gruppe hat den Schlüssel und der Satz erlaubt das Aufschließen per Klick (Merker Bit 0).
    // unlock: der Held steht am Schloss, die Tür geht auf und der Schlüssel ist verbraucht.
    bool unlock_point(GameSession& s, int exit, Vec3& at) override;
    void unlock(GameSession& s, int32_t hero, int exit) override;
    // Handel
    int32_t trader_near(const GameSession& s, float radius = 600.0f) const;
    TradeRequest trade_request(const GameSession& s, int32_t trader) const;
    // Kauft einen Gegenstand für den Helden; zieht den Preis ab, setzt die Spielvariable items_bought.
    bool buy(GameSession& s, int32_t trader, int type, const std::string& hero);
    // Kampf: alles fallen lassen, was die Figur trägt (außer keep). Passiert auch von selbst, wenn eine Figur mit
    // Gegenständen im selben Raum verschwindet (tick).
    void drop_all(GameSession& s, int32_t actor, const Vec3& pos);
    int ammo(const std::string& kind) const;
    bool consume_ammo(const std::string& kind, int n = 1);

    // Zähler der Skriptfunktionen (bedient / gesehen, Log).
    const std::map<uint32_t, uint64_t>& calls() const { return calls_; }

private:
    ItemInstance& make(int type, int count);
    ItemInstance* hero_item_of_type(const std::string& hero, int type, bool equipped_only);
    ItemInstance* party_item_of_type(const GameSession& s, int type);
    ItemInstance* ground_item_of_type(const std::string& room, int type);
    bool stacks(int type) const;
    void charge_items(GameSession& s);
    void charge_item(GameSession& s, ItemInstance& it, const ItemInfo& i);
    void add_to_hero(ItemInstance& it, const std::string& hero);
    void consume_one(ItemInstance& it);
    bool read_golem_scroll(GameSession& s, const Actor& hero, ItemInstance& it);
    ItemInstance* golem_scroll();  // of the party
    bool consume(GameSession& s, Actor& hero, ItemInstance& it);
    void play(GameSession& s, Actor& a, const char* anim);
    bool may_open(GameSession& s, int32_t hero_actor, int32_t chest);
    void tick_chests(GameSession& s);
    void spill_one(GameSession& s, const Actor& chest);
    void reveal_hidden(GameSession& s);
    void picked_up(const GameSession& s, int type);
    void show_received(const GameSession& s, int type, int ticks);  // Anzeige oben rechts
    std::string taken_key(const std::string& room, int type, const Vec3& pos) const;
    bool is_party_hero(const GameSession& s, int32_t handle) const;

    const GameDatabase& db_;
    ItemsData data_;
    ItemsState state_;
    // Where a hero is walking to: an item or a chest.
    struct Errand {
        int32_t item = 0, chest = 0;
    };
    void run_errands(GameSession& s);
    void run_errand(GameSession& s, int32_t hero, Errand errand);
    std::map<int32_t, Errand> pending_;
    int last_room_changes_ = -1;
    std::string room_;
    std::map<int32_t, Vec3> actor_pos_;  // letzte Lage der Figuren mit Gegenständen
    std::map<uint32_t, uint64_t> calls_;
};

}  // namespace silver::game
