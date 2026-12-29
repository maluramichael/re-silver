#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "ui/ui_assets.h"
#include "ui/widgets.h"

namespace silver {
class Surface;
}

namespace silver::ui {

// Spielmenü und Speichern/Laden (docs/module-ablauf.md). Texte aus global.eng, Ereignis MENU (belegt vorhanden):
// CONTINUE "Weiter", SAVE "Speichern", LOAD "Laden", OPTIONS "Optionen", MAIN "Hauptmenü", QUIT "Spiel beenden",
// SURE "Sind Sie sicher?", YES, NO, BACK, EMPTY "<Leer>", REPLACE "Vorhandene Datei ersetzen?", GAME_O "Game Over".
// Welche dieser Texte das Original im Spielmenü zeigt und wo, ist vermutet (Handbuch S. 4: Esc öffnet das
// Optionsmenü, dort "Load"); die Lage ist eigene Wahl.

struct GameMenuAction {
    enum Kind { None, Resume, Save, Load, Coop, Options, MainMenu, Quit };
    Kind kind = None;
};

// Esc im Spiel: Weiter, Speichern, Laden, Koop (eigene Zugabe), Optionen, Hauptmenü, Spiel beenden (die letzten beiden
// fragen nach). Als "Game Over" (Gruppe tot): Laden, Hauptmenü, Spiel beenden.
class GameMenu {
public:
    enum class Mode { Pause, GameOver };

    explicit GameMenu(const UiAssets& assets);
    // may_load false: guest of a co-op game, saves and the page Co-op belong to the host.
    void open(Mode m, bool can_save, bool may_load = true);
    Mode mode() const { return mode_; }
    bool confirming() const { return confirm_ != GameMenuAction::None; }

    GameMenuAction update(const UiInput& in);
    void draw(Surface& s) const;
    const std::vector<Button>& buttons() const { return buttons_; }

private:
    void build();

    const UiAssets& assets_;
    Mode mode_ = Mode::Pause;
    bool can_save_ = true, may_load_ = true;
    GameMenuAction::Kind confirm_ = GameMenuAction::None;
    std::vector<Button> buttons_;
};

// Ein Platz in der Liste (die Ablauf-Ansicht füllt ihn aus game::SaveStore).
struct SaveSlotView {
    bool used = false;
    bool broken = false;
    std::string name;
    std::string place;      // lesbarer Ort ("Davids Haus")
    std::string date;       // "02.12.2026 14:05"
    std::string play_time;  // "0:12:34"
    int preview_w = 0, preview_h = 0;
    std::vector<uint32_t> preview;  // 0x00RRGGBB
};

struct SavePageAction {
    enum Kind { None, Back, Save, Load, Delete };
    Kind kind = None;
    int slot = -1;
    std::string name;  // Save: eingegebener Name (Windows-1252)
};

// Speichern- und Laden-Seite (Handbuch S. 4): Liste der Plätze, Pfeiltasten blättern, Klick wählt; Vorschaubild,
// Ort, Datum und Spielzeit des gewählten Stands. Speichern: Klick auf einen Platz, Namen eingeben, "Speichern"
// (belegter Platz fragt REPLACE). Entf löscht den gewählten Stand (nach Rückfrage SURE, eigene Wahl; das Handbuch
// nennt keine Rückfrage).
class SaveLoadPage {
public:
    enum class Mode { Save, Load };

    explicit SaveLoadPage(const UiAssets& assets);
    void open(Mode m, std::vector<SaveSlotView> slots, int select = -1);
    // Liste neu setzen (nach Speichern oder Löschen), Auswahl bleibt.
    void set_slots(std::vector<SaveSlotView> slots);
    // Vorschlag für den Namen auf einem leeren Platz.
    void set_default_name(const std::string& n) { default_name_ = n; }
    void set_message(const std::string& m) { message_ = m; }
    Mode mode() const { return mode_; }
    int selected() const { return list_.selected(); }
    bool editing() const { return editing_; }
    const std::string& name() const { return name_; }

    // typed: in diesem Takt getippte Zeichen (Windows-1252), Rücktaste kommt als kKeyBack in `in`.
    SavePageAction update(const UiInput& in, const std::string& typed = std::string());
    void draw(Surface& s) const;

private:
    void build();
    void select(int slot);
    SavePageAction confirm_action();

    const UiAssets& assets_;
    Mode mode_ = Mode::Load;
    std::vector<SaveSlotView> slots_;
    ListBox list_;
    std::vector<Button> buttons_;
    std::vector<Button> confirm_buttons_;
    bool editing_ = false;
    std::string name_;
    std::string default_name_;
    std::string message_;
    enum class Confirm { None, Replace, Delete } confirm_ = Confirm::None;
};

}  // namespace silver::ui
