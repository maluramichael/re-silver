#pragma once
#include <algorithm>
#include <string>
#include <vector>

#include "game/key_bindings.h"
#include "game/key_names.h"
#include "re/perf.h"

namespace silver {
class AudioDevice;
namespace ui {
struct MenuSettings;
struct KeyRows;
}  // namespace ui
}  // namespace silver

namespace silver::game {

// Einstellungen (docs/module-ablauf.md). Die ersten Felder sind die des Originals nach Handbuch S. 5 ("Setting up
// options", "Sound"; Beschriftungen in global.eng); "Once set, all settings are automatically saved": die Engine
// schreibt sie bei jeder Änderung nach <exe>/silver.ini. Eine Schwierigkeitsstufe hat das Original nicht (belegt:
// weder Handbuch S. 5 noch die 313 Menütexte in global.eng nennen eine).
struct Settings {
    enum class Dialogue : int { Text = 0, Speech = 1, Both = 2 };             // COM_TEXT, COM_SPE, COM_D&S
    enum class ControlScheme : int { Classic = 0, Modern = 1 };               // Meilenstein 9 (vorbereitet)
    enum class Aspect : int { Classic4x3 = 0, Wide16x9 = 1, Wide16x10 = 2 };  // Meilenstein 9 (vorbereitet)
    enum class Filter : int { Pixel = 0, Smooth = 1, Edge = 2 };  // Hochskalieren des Hintergrunds (vorbereitet)

    // Original (Handbuch S. 5)
    int brightness = 50;                                            // BRIGHT 0..100, 50 = unverändert (eigene Wahl)
    bool menu_auto_close = true;                                    // MENU_SET, Exe 0x6c8070: an
    bool energy_always = true;                                      // ENERGY: Immer / Kampf
    bool auto_change_weapons = true;                                // AUTO_RAN
    Dialogue dialogue = Dialogue::Speech;                           // DIALOGUE, Vorgabe wie in der Exe (0x6c8078)
    bool left_hand_mouse = false;                                   // LFTMOUSE: Maustasten getauscht
    int sfx_volume = 100, music_volume = 100, speech_volume = 100;  // 0..100, ganz links = aus (Handbuch S. 5)

    // Eigene Zusätze
    bool original_mode = false;  // alle Abweichungen aus, die eigenen Werte darunter bleiben gespeichert
    bool skip_intro = true;  // Firmenlogo und Intro (info.avi, intro.avi) beim Start überspringen, Vorgabe an; aus =
                             // wie im Original. Esc oder Klick überspringt einen laufenden Film immer
    bool unlimited_party = false;  // mehr als drei Helden (Original: David und zwei Gefährten, Handbuch S. 15)
    bool save_anywhere = true;     // Speichern im Spielmenü (Original: nur beim Chronisten, Handbuch S. 4)
    ControlScheme controls = ControlScheme::Classic;
    // Internes Menü (game/internal_menu.h): Taste (Virtual-Key-Code, silver.ini: Name wie "F10", game/key_names.h) und
    // Entwicklerreiter darin, nur mit Haken im Launcher (Seite Workshop).
    int menu_key = kDefaultMenuKey;
    KeyBindings keys;  // wählbare Tasten der Steuerung (Optionen > Tastatur konfigurieren, silver.ini taste_*)
    bool developer_tabs = false;
    bool cheats = false;      // tab "Teleporter" of the internal menu, for testers (docs/testing.md)
    int window_scale = 0;     // Fenster = Ausgabe x Faktor, 0 = größter, der auf die Arbeitsfläche passt
    bool fullscreen = false;  // Vollbild beim Start, Alt+Enter schaltet um und speichert (docs/module-anzeige.md)
    bool fullscreen_exclusive = false;        // Vollbild mit Wechsel des Bildschirmmodus statt randlos
    bool integer_scaling = true;              // ganzzahlig vergrößern (gfx/viewport.h), sonst einpassen
    bool blur_borders = true;                 // Ränder unscharf, sonst schwarz
    int output_width = 0, output_height = 0;  // Fenster und exklusives Vollbild, 0: automatisch
    // Breiteste Spielansicht bei 480 Zeilen: 640 bei 4:3 und im Original-Modus, sonst nach Seitenverhältnis.
    int view_max_width() const {
        if (original_mode || aspect == Aspect::Classic4x3) return 640;
        return aspect == Aspect::Wide16x9 ? 854 : 768;
    }
    Aspect aspect = Aspect::Classic4x3;  // Spielansicht: breite Räume zeigen mehr (view_max_width)
    // Direct3D 9 zeigt das Bild nur an und skaliert es auf der Grafikkarte (platform/present_d3d9_win32.h); Vorgabe
    // GDI. filter Smooth: bilinear statt Punkt, nur mit Direct3D (GDI streckt immer als Punkt), Edge wirkt nicht.
    bool direct3d = false;
    Filter filter = Filter::Pixel;
    // Szene in Ausgabeauflösung: Faktor 1 (aus) bis 4. Figuren, Boden und Schatten werden mit dem Faktor gerastert
    // statt vergrößert (GameView::draw_sharp), der Hintergrund bleibt das vorgerenderte Bild. Im Original-Modus aus.
    // 0 = automatisch: der Faktor folgt der Fensterhöhe (sharp_factor(client_height)).
    int sharp = 1;
    // Frame rate display like Fraps (re/perf.h), drawn on the shown window only; Ctrl+F11 changes the level.
    re::perf::Level performance_display = re::perf::kDefaultLevel;
    re::perf::Corner performance_corner = re::perf::kDefaultCorner;
    // Co-op (docs/coop.md), set on its page: what others read, and the figure as a guest (coop::kFigures).
    std::string player_name = kDefaultPlayerName;
    int player_figure = 0;
    static constexpr const char* kDefaultPlayerName = "Silver";
    static constexpr int kPlayerFigures = 5;
    static constexpr size_t kLongestPlayerName = 16;
    int sharp_factor(int client_height = 480) const {
        if (original_mode) return 1;
        if (sharp > 0) return sharp;
        return std::clamp((client_height + 240) / 480, 1, 4);  // gerundet auf ein Vielfaches von 480
    }

    // Was wirklich gilt: im Original-Modus Speichern nur beim Chronisten, Startfilme, klassische Steuerung.
    size_t party_limit() const { return unlimited_party && !original_mode ? 99 : 3; }
    bool save_allowed() const { return save_anywhere && !original_mode; }
    bool intro_skipped() const { return skip_intro && !original_mode; }
    // Entwicklerreiter des internen Menüs gelten nie im Original-Modus.
    bool menu_developer() const { return developer_tabs && !original_mode; }
    bool menu_cheats() const { return cheats && !original_mode; }
    bool modern_controls() const { return controls == ControlScheme::Modern && !original_mode; }
    bool subtitles() const { return dialogue != Dialogue::Speech; }
    bool speech() const { return dialogue != Dialogue::Text; }
    bool operator==(const Settings& o) const;
    bool operator!=(const Settings& o) const { return !(*this == o); }
};

// silver.ini: "[abschnitt]" und "schlüssel=wert" je Zeile, ";" oder "#" beginnt einen Kommentar. Unbekannte
// Schlüssel und unlesbare Werte werden übergangen (Meldung in warnings), Werte auf ihren Bereich geklemmt.
Settings parse_settings(const std::string& text, std::vector<std::string>* warnings = nullptr);
std::string format_settings(const Settings& s);
// Startfilme (Firmenlogo, Intro) überspringen? -playintro (Filme wie im Original) schlägt -skipintro, beide schlagen
// silver.ini (skipintro, Vorgabe ja). Esc oder Klick überspringt einen laufenden Film unabhängig davon
// (app/game_shell.cpp).
// "WxH" (320x240 bis 7680x4320); sonst false, w und h bleiben.
bool parse_resolution(const std::string& v, int& w, int& h);

bool skip_startup_movies(const Settings& s, bool force_skip, bool force_play);
// Fehlt die Datei, gelten die Vorgaben.
Settings load_settings(const std::string& path, std::vector<std::string>* warnings = nullptr);
void save_settings(const std::string& path, const Settings& s);
std::string default_settings_path();  // <exe>/silver.ini

// Abgleich mit dem Optionsmenü (ui::MainMenu).
ui::MenuSettings to_menu(const Settings& s);
// Seite "Tastatur konfigurieren" des Optionsmenüs: Aktionen, Vorgaben, Tastennamen (Karte #3386).
ui::KeyRows menu_key_rows(ui::Lang lang);
void from_menu(Settings& s, const ui::MenuSettings& m);

// Lautstärke 0..100 als Faktor. Quadratisch (eigene Wahl): ein Schieber in der Mitte klingt etwa halb so laut.
float volume_gain(int percent);
// Effekte, Sprache, Musik an die Kategorien des Mischers (docs/module-ton.md).
void apply_audio_settings(const Settings& s, AudioDevice& device);
// Showcase und Aufnahme: die Vorgaben (nie silver.ini), auf Wunsch ohne Hintergrundmusik (-showcase-nomusic).
void apply_showcase_audio(AudioDevice& device, bool music);
// Helligkeit als Tabelle je Farbkanal (Gamma, 50 = unverändert, 0 dunkler, 100 heller; eigene Wahl).
void brightness_table(int brightness, unsigned char out[256]);

}  // namespace silver::game
