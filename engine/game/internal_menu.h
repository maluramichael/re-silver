#pragma once
#include <string>

#include "game/input.h"
#include "game/settings.h"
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
};
bool internal_menu_allowed(const MenuRun& run);

// Was die Zeilen "Load game" und "Save game" gerade dürfen; der Ablauf (app/game_shell.cpp) füllt es je Takt.
struct MenuContext {
    bool load_ok = false;  // die Laden-Seite ist von hier erreichbar
    bool save_ok = false;  // Settings::save_allowed, ein Spiel läuft und can_save
};

// Das interne Menü aller re-Nachbauten (re-playbook Abschnitt 37): die Zeilen aus game/settings_menu.h, Bedienung mit
// der Tastatur, Zeichnen mit der Spielschrift (ui/menu_canvas.h). Solange es offen ist, gehört ihm die Eingabe: der
// Ablauf lässt Spiellogik und Zustandsmaschine stehen (wie beim Spielmenü, die Zeit läuft weiter) und gibt dem Spiel
// nichts. Änderungen gelten sofort: update ändert die Einstellungen und meldet es, der Ablauf wendet sie an und
// speichert silver.ini.
//
// Tasten (Menü offen): Pfeile wählen und ändern, Enter und Leertaste lösen aus (bei einer Tastenzeile: nächste Taste
// binden, Esc bricht ab), Q und E oder Tab und Umschalt+Tab wechseln den Reiter, Esc schließt. Die Menütaste
// (Settings::menu_key) öffnet und schließt. Die Maus bedient das Menü nicht.
class InternalMenu {
public:
    enum class Action { None, LoadGame, SaveGame };

    struct Result {
        bool consumed = false;          // das Menü war offen oder wurde in diesem Takt bedient: Eingabe gehört ihm
        bool settings_changed = false;  // update hat Settings geändert: anwenden und speichern
        bool dev_changed = false;       // Entwicklerzeile geändert: combat_bot(), autopilot() neu anwenden
        Action action = Action::None;   // gewählte Zeile "Load game" oder "Save game", Menü ist dann geschlossen
    };

    InternalMenu();
    ~InternalMenu() = default;
    InternalMenu(const InternalMenu&) = delete;
    InternalMenu& operator=(const InternalMenu&) = delete;
    InternalMenu(InternalMenu&&) = delete;
    InternalMenu& operator=(InternalMenu&&) = delete;

    void set_allowed(bool on) { menu_.set_allowed(on); }
    bool is_open() const { return menu_.is_open(); }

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
    void open(const Settings& settings);
    void bind_key(const InputFrame& in);
    void navigate(const InputFrame& in);
    Action take_action();

    re::menu::Menu menu_;
    MenuContext ctx_;
    Action pending_ = Action::None;
};

}  // namespace silver::game
