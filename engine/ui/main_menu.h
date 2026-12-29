#pragma once
#include <string>
#include <vector>

#include "assets/image.h"
#include "ui/key_rows.h"
#include "ui/ui_assets.h"
#include "ui/widgets.h"

namespace silver {
class Surface;
}

namespace silver::ui {

// Einstellungen des Optionsmenüs (Handbuch S. 5, Beschriftungen aus global.eng). Die Spiellogik liest sie nach
// MenuAction::SettingsChanged; Speichern ist ihre Sache ("Einstellungen werden automatisch gespeichert").
struct MenuSettings {
    int brightness = 50;                                            // BRIGHT, Schieber 0 bis 100
    bool menu_auto_close = true;                                    // MENU_SET
    bool energy_always = true;                                      // ENERGY: ALWAYS oder BATTLES
    bool auto_change_weapons = true;                                // AUTO_RAN
    int dialogue = 1;                                               // DIALOGUE: 0 COM_TEXT, 1 COM_SPE, 2 COM_D&S
    bool left_hand_mouse = false;                                   // LFTMOUSE
    int sfx_volume = 100, music_volume = 100, speech_volume = 100;  // SFX_VOL, MUS_VOL, SPEC_VOL; ganz links = aus
    std::vector<int> keys;  // Tastenbelegung (Virtual-Key-Codes) in der Reihenfolge von MainMenu::set_key_rows
    bool modern_controls =
        false;  // eigene Zeile "Steuerung" (nicht im Original): klassisch oder modern (WASD, Aktionstasten)
};

// Ein Spielstand in der Liste "Laden" (die Spiellogik liefert sie; leer heißt freier Platz, Text EMPTY).
struct SaveSlot {
    std::string name;
    bool used = false;
};

struct MenuAction {
    enum Kind { None, NewGame, Load, Coop, Quit, SettingsChanged };
    Kind kind = None;
    int slot = -1;  // bei Load
};

// Hauptmenü auf dem Titelbild levels/menu.raw (Handbuch S. 4: "START" beginnt ein neues Spiel, "LOAD" lädt).
// Seiten: Hauptmenü (START, LOAD, Koop als eigene Zugabe, OPTIONS, QUIT), Laden, Optionen (PREFS, SOUND, BACK),
// Einstellungen, Sound, Beenden-Frage (SURE, YES, NO). Esc oder rechte Maustaste gehen eine Seite zurück. Lage der
// Einträge: eigene Wahl (vermutet), das Titelbild hat keine Knöpfe; Schrift font.spr, Untermenüs systfont.spr.
class MainMenu {
public:
    enum class Page { Main, Load, Options, Prefs, Sound, Keys, ConfirmQuit };

    explicit MainMenu(const UiAssets& assets);

    void set_settings(const MenuSettings& s);
    const MenuSettings& settings() const { return settings_; }
    void set_save_slots(std::vector<SaveSlot> slots);
    Page page() const { return page_; }
    void open(Page p);
    // Seite "Tastatur konfigurieren" (Karte #3386): Beschriftungen je Aktion, Vorgabetasten, Name einer Taste, ob eine
    // Taste belegbar ist. Ohne Aufruf bleibt der Eintrag im Optionsmenü gesperrt.
    void set_key_rows(KeyRows rows);
    // false: Seiten über dem laufenden Spiel zeichnen statt über dem Titelbild (Optionen im Spielmenü).
    void set_show_title(bool on) { show_title_ = on; }

    MenuAction update(const UiInput& in);
    void draw(Surface& s) const;
    // Alle Knöpfe der aktuellen Seite (für Tests und Bildbelege).
    const std::vector<Button>& buttons() const { return buttons_; }

private:
    void build();
    void build_prefs();
    void build_keys();
    MenuAction capture_key(const UiInput& in);
    void on_button(int fired, MenuAction& act);
    bool toggle_setting(int id);
    void draw_widgets(Surface& s) const;
    std::string on_off(bool v) const;
    std::string dialogue_text() const;

    const UiAssets& assets_;
    RawImage title_;
    MenuSettings settings_;
    std::vector<SaveSlot> slots_;
    Page page_ = Page::Main;
    std::vector<Button> buttons_;
    std::vector<Slider> sliders_;
    std::vector<std::string> slider_labels_;
    ListBox saves_;
    bool show_title_ = true;
    KeyRows key_rows_;
    int capture_ = -1;  // Zeile der Seite Tasten, die auf eine Taste wartet
};

}  // namespace silver::ui
