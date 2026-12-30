#pragma once
#include <string>
#include <vector>

#include "game/input.h"
#include "game/settings.h"
#include "game/settings_menu.h"
#include "game/teleport.h"
#include "re/menu.h"
#include "ui/ui_assets.h"

namespace silver {
class Surface;
}

namespace silver::game {

// Läuft der Lauf von allein oder unsichtbar? Dann öffnet das interne Menü nie (re-playbook Abschnitte 18 und 30: ein
// bedientes Menü zählt dort als Hilfe).
struct MenuRun {
    bool background = false;  // Hintergrundmodus (platform/window.h background_mode)
    bool autopilot = false;   // -autopilot
    bool combat_bot = false;  // -combat-bot
    bool scripted = false;    // -input
    bool headless = false;    // -headless
    // Nur für Tests: SILVER_MENU_TEST (internal_menu_test_switch) lässt das Menü auch im Hintergrundmodus zu, damit
    // sich F10 im unsichtbaren Fenster prüfen lässt. Autopilot, Kampfbot, Eingabefolge und kopflos bleiben gesperrt.
    bool test_switch = false;
};
bool internal_menu_allowed(const MenuRun& run);
// The performance display (re/perf.h) stays off in the same runs, and in every run that writes pictures (-shot):
// test screenshots, autopilot recordings and comparison pictures stay clean.
bool performance_display_allowed(const MenuRun& run, bool takes_pictures);
// SILVER_MENU_TEST gesetzt (jeder Wert außer leer und "0"). Eine Umgebungsvariable, kein Startschalter: der Launcher
// braucht kein Feld dafür (docs/launcher.md), ein Spieler kommt nie in die Lage, sie zu setzen.
bool internal_menu_test_switch();

// Was die Zeilen "Load game" und "Save game" gerade dürfen; der Ablauf (app/game_shell.cpp) füllt es je Takt.
struct MenuContext {
    bool load_ok = false;  // die Laden-Seite ist von hier erreichbar
    bool save_ok = false;  // Settings::save_allowed, ein Spiel läuft und can_save
};

// Für das Log (Rauchlauf tools/menu-smoke.py): "Fenster x,y,w,h Reiter x,y,w,h;... Zeilen x,y,w,h;...".
std::string geometry_text(const re::menu::Layout& layout);

// Das interne Menü aller re-Nachbauten (re-playbook Abschnitt 37): die Zeilen aus game/settings_menu.h, Bedienung mit
// der Tastatur, Zeichnen mit der Spielschrift (ui/menu_canvas.h). Solange es offen ist, gehört ihm die Eingabe: der
// Ablauf lässt Spiellogik und Zustandsmaschine stehen (wie beim Spielmenü, die Zeit läuft weiter) und gibt dem Spiel
// nichts. Änderungen gelten sofort: update ändert die Einstellungen und meldet es, der Ablauf wendet sie an und
// speichert silver.ini.
//
// Tasten (Menü offen): Pfeile wählen und ändern, Enter und Leertaste lösen aus (bei einer Tastenzeile: nächste Taste
// binden, Esc bricht ab), Q und E oder Tab und Umschalt+Tab wechseln den Reiter, Esc schließt. Die Menütaste
// (Settings::menu_key) öffnet und schließt.
//
// Maus (nach set_assets): Zeile anklicken wählt sie und löst aus (Schalter und Auswahl schalten weiter, Aktionen
// laufen, die Tastenzeile wartet auf eine Taste); Zahlenzeilen ändern um einen Schritt, links der Fenstermitte
// zurück, rechts davon vor. Reiter anklicken wechselt ihn. Rechtsklick und Linksklick außerhalb des Fensters sind
// "zurück" wie Esc (beim Tastenfang: abbrechen). Die Maus über einer Zeile wählt sie. Schließt ein Klick das Menü,
// bekommt das Spiel Druck und Loslassen dieses Klicks nicht. Das Mausrad gibt es nicht (das Fenster meldet es nicht).
// Die Trefferflächen kommen aus Menu::layout, derselben Rechnung wie das Bild.
class InternalMenu {
public:
    enum class Action { None, LoadGame, SaveGame, Teleport };

    struct Result {
        bool consumed = false;          // das Menü war offen oder wurde in diesem Takt bedient: Eingabe gehört ihm
        bool settings_changed = false;  // update hat Settings geändert: anwenden und speichern
        bool dev_changed = false;       // Entwicklerzeile geändert: combat_bot(), autopilot() neu anwenden
        Action action = Action::None;   // gewählte Zeile "Load game", "Save game" oder "Jump", Menü ist dann zu
        std::string room;               // Action::Teleport: target "area/room"
        Gear gear = Gear::Carried;      // Action::Teleport: what the party has afterwards
    };

    InternalMenu();
    ~InternalMenu() = default;
    InternalMenu(const InternalMenu&) = delete;
    InternalMenu& operator=(const InternalMenu&) = delete;
    InternalMenu(InternalMenu&&) = delete;
    InternalMenu& operator=(InternalMenu&&) = delete;

    void set_allowed(bool on) {
        allowed_ = on;
        menu_.set_allowed(on);
    }
    // Adds the tab "Teleporter" (rows Area, Room, Equipment, Jump) for these rooms; empty: no tab. Only with cheats
    // switched on (Settings::menu_cheats). Closes the menu.
    void set_teleporter(std::vector<TeleportArea> areas);
    // "area/room" the rows Area and Room stand on; empty without teleporter.
    std::string teleport_target() const;
    // Schriftmaße für die Maus; ohne sie bedient nur die Tastatur.
    void set_assets(const ui::UiAssets& assets);
    // Trefferflächen des offenen Menüs auf einer w x h großen Fläche (leer, wenn zu oder ohne set_assets).
    re::menu::Layout geometry(int w, int h) const;
    int tab() const { return menu_.tab(); }
    int row() const { return menu_.row(); }
    bool is_open() const { return menu_.is_open(); }
    // A setting changed outside the menu (Ctrl+F11): without this the open menu writes its old row back.
    void refresh(const Settings& settings) { settings_to_menu(settings, menu_); }

    // Eingabe eines Takts. Bei geschlossenem Menü öffnet die Menütaste es (Zeilen aus `settings`, Entwicklerreiter
    // nach Settings::menu_developer); bei offenem läuft die Bedienung.
    Result update(const InputFrame& in, Settings& settings, const MenuContext& ctx);
    void draw(Surface& s, const ui::UiAssets& assets) const;
    // Was die Schleife dem Spiel gibt, solange das Menü die Eingabe hat: nichts gedrückt, die Maus bleibt, wo sie war.
    static InputFrame withheld(const InputFrame& in);

    // Entwicklerzeilen (nur wirksam, solange der Reiter freigeschaltet ist: sonst bleiben sie aus).
    bool combat_bot() const { return menu_.value("combat_bot") != 0; }
    bool autopilot() const { return menu_.value("autopilot") != 0; }

private:
    re::menu::Hooks make_hooks();
    std::string label(std::string_view id) const;
    void grey_saves();  // Load and Save as the context allows
    void open(const Settings& settings);
    void bind_key(const InputFrame& in);
    void navigate(const InputFrame& in);
    void mouse(const InputFrame& in);
    void click_row(int row, bool right_half);
    bool mouse_still_held(const InputFrame& in);
    Action take_action();
    int area() const;
    void wrap_room(int area_before, int room_before);
    bool closing_key_held(const InputFrame& in);
    void remember_closing(const InputFrame& in, int menu_key);  // the click or key that closed the menu

    re::menu::Menu menu_;
    MenuContext ctx_;
    Action pending_ = Action::None;
    re::menu::Canvas metrics_;  // nur text_width und char_h (ui::make_measure_canvas); leer: keine Maus
    bool pointer_known_ = false;
    int pointer_x_ = 0, pointer_y_ = 0;
    bool mouse_block_ = false;  // ein Klick hat das Menü geschlossen: Druck und Loslassen gehören nicht dem Spiel
    int held_key_ = 0;          // key that closed the menu: the game gets no input until it is let go
    bool allowed_ = true;
    std::vector<TeleportArea> areas_;
    std::vector<const char*> area_names_, room_names_;  // Choice names of the rows Area and Room, one per index
};

}  // namespace silver::game
