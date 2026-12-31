#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "game/command.h"
#include "game/dialog_trade.h"
#include "game/items_system.h"
#include "game/key_bindings.h"
#include "game/trade_cart.h"
#include "ui/hud.h"
#include "ui/inventory.h"
#include "ui/pie_menu.h"

namespace silver {

class GameData;
class Surface;
struct Model;
struct SceneActor;
struct Animation;

namespace game {
class GameSession;
struct Actor;
struct InputFrame;
}  // namespace game

// Gegenstände im Fenster des Spiels (docs/module-gegenstaende.md): Kreismenü (ui::PieMenu, rechte Taste, Handbuch
// S. 10; moderne Steuerung: KeyAction::RingMenu), Inventarfenster (ui::InventoryWindow, Rucksack > Inventar, Handbuch
// S. 12) mit Benutzen per Klick und Abgeben per Ziehen auf ein Porträt (docs/module-oberflaeche.md), Handelsfenster
// (Handbuch S. 16), Gegenstände und Truhen im Raum mit Handzeiger und Aufheben per Klick (S. 9), Schlüsselsymbol über
// verschlossenen Türen (S. 9), Modelle am Boden und in der Hand. Die Logik steckt im ItemSystem (engine/game), hier nur
// Eingabe und Darstellung.
//
// Einhängen in app/game_view.cpp: update() vor HUD und Eingabeschema (true = Eingabe verbraucht), fill() nach
// party_view(), decorate()/add_ground() beim Aufbau der Szene, draw() nach dem HUD, cursor_kind()/draw_cursor()
// beim Mauszeiger. Den Handel einer $-Antwort öffnet update() selbst (game::DialogTrade).
class GameItemsUi {
public:
    GameItemsUi(const GameData& data, const ui::UiAssets& assets, game::ItemSystem& items);
    ~GameItemsUi();

    // Befehlszeile von -game: -item n (David bekommt Gegenstand n), -equip n (und rüstet ihn aus), -gold n,
    // -drop n (Gegenstand n liegt beim Start 250 Einheiten neben David). Werte als Paare (Schalter, Wert).
    static bool is_option(const std::string& a);
    void apply_options(const std::vector<std::string>& args, game::GameSession& g);

    bool update(game::InputFrame& in, game::GameSession& g);
    void fill(const game::GameSession& g, ui::PartyView& pv) const;
    void decorate(const game::GameSession& g, const game::Actor& a, SceneActor& sa);
    void add_ground(const game::GameSession& g, std::vector<SceneActor>& list);
    void draw(Surface& s, const game::GameSession& g, const ui::PartyView& pv);
    int cursor_kind() const { return cursor_; }  // -1: keine Vorgabe (Zeiger des Eingabeschemas)
    void draw_cursor(Surface& s, int mx, int my) const;

    bool window_open() const { return pie_open_ || inventory_open_ || trade_.is_open(); }
    // Das Inventar füllt das Bild: keine Leiste darunter, die Welt steht wie im Original.
    bool inventory_open() const { return inventory_open_; }
    // The ring menu opened near an edge and wants the pointer at its centre (exe 0x4f6020), coordinates of the ui.
    // Once.
    bool take_pointer(int& x, int& y);
    // Guest of a co-op game: orders go to the host instead of to the session (docs/coop.md).
    void set_remote(std::function<void(const game::Command&)> remote) { remote_ = std::move(remote); }
    void set_keys(const game::KeyBindings& k) { keys_ = k; }  // vorige Waffen (Karte #3386), Kreismenü
    // Modern controls: the ring menu opens with its key, the right button stays free (it gets the shield).
    void set_modern(bool on) { modern_ = on; }
    void set_auto_close(bool on) { auto_close_ = on; }   // ring menu closes after using an item
    void set_room_white(int sum) { room_white_ = sum; }  // hellste Farbe der Raumpalette, fürs Entfärben
    bool trade_open() const { return trade_.is_open(); }

private:
    std::function<void(const game::Command&)> remote_;
    game::KeyBindings keys_;
    struct ModelFile;
    const Model* model(const std::string& rel);
    const Animation* spin_anim();
    int current_hero(const game::GameSession& g) const;
    int32_t hero_handle(const game::GameSession& g, int index) const;
    void log_room(const game::GameSession& g);
    static void play(game::GameSession& g, ui::MenuSound sound);
    void submit(game::GameSession& g, const game::Command& c) const;
    bool order(game::GameSession& g, int32_t hero, const game::Command& c);
    // true: a merchant answer owns the input of this frame.
    bool follow_dialog(const game::InputFrame& in, game::GameSession& g);
    bool update_pie(const game::InputFrame& in, game::GameSession& g);
    bool update_inventory(const game::InputFrame& in, game::GameSession& g);
    bool update_trade(const game::InputFrame& in, game::GameSession& g);
    bool update_world(game::InputFrame& in, game::GameSession& g);
    void draw_trade(Surface& s, const game::GameSession& g) const;
    std::string item_name(int type) const;

    const GameData& data_;
    const ui::UiAssets& assets_;
    game::ItemSystem& items_;
    ui::PieMenu pie_;
    ui::InventoryWindow inventory_;
    ui::Hud hud_;  // nur für die Lage der Porträts (Abgeben per Ziehen)
    bool pie_open_ = false, inventory_open_ = false;
    bool move_pointer_ = false;
    bool auto_close_ = true;
    bool modern_ = false;
    int current_ = 0;      // Held im Kreismenü/Inventar (Platz in der Gruppe)
    int drag_index_ = -1;  // Inventar: gedrückte Zelle
    int32_t drag_uid_ = 0;
    int room_white_ = 765;
    int drag_x_ = 0, drag_y_ = 0;
    bool dragging_ = false;
    int drag_mx_ = 0, drag_my_ = 0;
    game::TradeCart trade_;
    game::DialogTrade dialog_trade_;
    int cursor_ = -1;
    int hover_key_ = -1;  // Schlüssel der verschlossenen Tür unter der Maus
    int last_room_changes_ = -1;
    std::map<std::string, std::unique_ptr<ModelFile>> models_;
    std::unique_ptr<Animation> spin_;
    bool spin_loaded_ = false;
};

}  // namespace silver
