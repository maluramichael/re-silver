// Spielablauf (engine/game/shell_flow, docs/module-ablauf.md) ohne Fenster: Zustandsübergänge, Aufträge an die
// Ansicht, Spielmenü und Speichern/Laden-Seite der Oberfläche, ein Durchlauf Neues Spiel, Speichern, Hauptmenü, Laden.
#include <memory>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "core/file.h"
#include "game/game_session.h"
#include "game/savegame.h"
#include "game/shell_flow.h"
#include "ui/game_menu.h"
#include "ui/ui_assets.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;
using State = ShellFlow::State;
using Kind = ShellFlow::Request::Kind;

namespace {

std::string requests_text(const std::vector<ShellFlow::Request>& r) {
    std::string s;
    for (const ShellFlow::Request& q : r) {
        if (!s.empty()) s += ",";
        switch (q.kind) {
            case Kind::PlayMovie:
                s += "film:" + q.movie;
                break;
            case Kind::NewGame:
                s += "neu";
                break;
            case Kind::LoadGame:
                s += "laden:" + std::to_string(q.slot);
                break;
            case Kind::JoinGame:
                s += "beitreten";
                break;
            case Kind::EndGame:
                s += "ende";
                break;
            case Kind::Quit:
                s += "beenden";
                break;
        }
    }
    return s;
}

void expect(ShellFlow& f, State st, const std::string& req, const std::string& what) {
    const std::string got = requests_text(f.take_requests());
    check(f.state() == st && got == req, what + ": " + state_name(f.state()) + " [" + got + "]");
}

ui::UiInput click(const ui::Button& b, bool release) {
    ui::UiInput in;
    in.mouse_x = b.rect().x + b.rect().w / 2;
    in.mouse_y = b.rect().y + b.rect().h / 2;
    in.left_down = !release;
    in.left_pressed = !release;
    in.left_released = release;
    return in;
}

// Knopf drücken und loslassen (Button löst beim Loslassen aus).
template <typename Page>
auto press(Page& p, size_t index) {
    const ui::Button b = p.buttons()[index];
    p.update(click(b, false));
    return p.update(click(b, true));
}

ui::UiInput key(int vk) {
    ui::UiInput in;
    in.key_pressed[vk] = true;
    return in;
}

}  // namespace

SILVER_TEST_DATA(shell_startup) {
    GameData data(game_dir);
    for (const std::string& m : ShellFlow::startup_movies(true))
        check(file_exists(data.path(m)), "Startfilm vorhanden: " + m);

    ShellFlow f;
    f.start(true);
    expect(f, State::Movie, "film:intro/info.avi", "Start mit Intro: Firmenlogo");
    f.movie_finished();
    expect(f, State::Movie, "film:intro/intro.avi", "dann Intro");
    f.escape();
    expect(f, State::Movie, "film:intro/silver2.smk", "Esc überspringt das Intro, Titel");
    f.movie_finished();
    expect(f, State::MainMenu, "", "dann Hauptmenü");
    check(!f.in_game() && !f.game_running(), "kein Spiel geladen");

    ShellFlow g;
    g.start(false);
    expect(g, State::Movie, "film:intro/silver2.smk", "ohne Intro: nur der Titel");
    g.escape();
    expect(g, State::MainMenu, "", "Esc auf dem Titel: Hauptmenü");
}

SILVER_TEST(shell_transitions) {
    ShellFlow f;
    f.start(false);
    f.movie_finished();
    f.take_requests();

    f.escape();
    expect(f, State::MainMenu, "", "Esc im Hauptmenü bleibt (Beenden fragt das Menü selbst)");
    f.open_options();
    expect(f, State::MainOptions, "", "Hauptmenü: Optionen");
    f.escape();
    expect(f, State::MainMenu, "", "Optionen: Esc zurück");
    f.open_load();
    expect(f, State::MainLoad, "", "Hauptmenü: Laden");
    f.load(4);
    expect(f, State::Playing, "laden:4", "Stand 5 laden");
    f.load_failed();
    expect(f, State::MainLoad, "", "Laden fehlgeschlagen: zurück auf die Laden-Seite");
    check(!f.in_game(), "kein Spiel nach fehlgeschlagenem Laden aus dem Hauptmenü");
    f.back();
    f.new_game();
    expect(f, State::Playing, "neu", "Neues Spiel");
    check(f.in_game() && f.game_running(), "Spiel läuft");
    f.new_game();
    expect(f, State::Playing, "", "Neues Spiel im Spiel wird übergangen");

    f.escape();
    expect(f, State::GameMenu, "", "Esc im Spiel: Spielmenü");
    check(f.in_game() && !f.game_running(), "Spiel angehalten");
    f.escape();
    expect(f, State::Playing, "", "Esc im Spielmenü: weiter");
    f.escape();
    f.resume();
    expect(f, State::Playing, "", "Weiter");

    f.escape();
    f.open_save();
    expect(f, State::GameSave, "", "Spielmenü: Speichern");
    f.saved();
    expect(f, State::GameMenu, "", "nach dem Speichern zurück ins Spielmenü");
    f.set_save_allowed(false);
    f.open_save();
    expect(f, State::GameMenu, "", "Speichern abgeschaltet (nur beim Chronisten)");
    f.set_save_allowed(true);
    f.open_load();
    expect(f, State::GameLoad, "", "Spielmenü: Laden");
    f.escape();
    expect(f, State::GameMenu, "", "Laden: Esc zurück ins Spielmenü");
    f.open_load();
    f.load(2);
    expect(f, State::Playing, "laden:2", "im Spiel laden");
    f.load_failed();
    expect(f, State::GameLoad, "", "fehlgeschlagen: Laden-Seite, altes Spiel bleibt");
    check(f.in_game(), "altes Spiel bleibt geladen");
    f.back();
    f.open_options();
    expect(f, State::GameOptions, "", "Spielmenü: Optionen");
    f.back();
    expect(f, State::GameMenu, "", "Optionen: zurück");
    f.resume();

    f.open_chronicler_save();
    expect(f, State::GameSave, "", "Chronist: Speichern-Seite");
    f.escape();
    expect(f, State::Playing, "", "Chronist: Esc zurück ins Spiel");
    f.open_chronicler_save();
    f.saved();
    expect(f, State::Playing, "", "Chronist: nach dem Speichern weiter");
    const bool allowed = f.save_allowed();
    f.set_save_allowed(false);  // save_anywhere=no: nur noch beim Chronisten
    f.open_chronicler_save();
    expect(f, State::GameSave, "", "Chronist: Speichern-Seite auch ohne save_anywhere");
    f.back();
    f.set_save_allowed(allowed);

    f.party_defeated();
    expect(f, State::GameOver, "", "Gruppe besiegt");
    f.escape();
    expect(f, State::GameOver, "", "Esc ändert nichts");
    f.open_load();
    expect(f, State::GameLoad, "", "Gruppe besiegt: Laden");
    f.back();
    expect(f, State::GameOver, "", "zurück zur Auswahl");
    f.main_menu();
    expect(f, State::MainMenu, "ende", "Hauptmenü beendet das Spiel");
    check(!f.in_game(), "kein Spiel mehr");

    f.new_game();
    f.take_requests();
    f.game_completed();
    expect(f, State::Credits, "ende", "Spielende: Abspann-Bildschirm, kein weiterer Film");
    f.movie_finished();
    expect(f, State::Credits, "", "ein Filmende betrifft den Abspann nicht");
    f.credits_finished();
    expect(f, State::MainMenu, "", "nach dem Abspann ins Hauptmenü");

    f.new_game();
    f.game_completed();
    f.take_requests();
    f.escape();
    expect(f, State::MainMenu, "", "Esc bricht den Abspann ab");

    f.new_game();
    f.escape();
    f.take_requests();
    f.quit();
    expect(f, State::Quit, "ende,beenden", "Beenden aus dem Spielmenü");
}

SILVER_TEST(shell_coop) {
    const auto main_menu = [] {
        ShellFlow f;
        f.start(false);
        f.movie_finished();
        f.take_requests();
        f.open_coop();
        return f;
    };
    ShellFlow f = main_menu();
    expect(f, State::MainCoop, "", "main menu: co-op");
    f.escape();
    expect(f, State::MainMenu, "", "and back");
    f = main_menu();
    f.new_game();
    expect(f, State::Playing, "neu", "host a new game");
    f = main_menu();
    f.open_load();
    f.escape();
    expect(f, State::MainMenu, "", "host a saved game, but none was picked");
    f = main_menu();
    f.join_game();
    expect(f, State::Playing, "beitreten", "the host has let us in");
    f.escape();
    f.open_coop();
    expect(f, State::GameCoop, "", "game menu: co-op");
    f.escape();
    expect(f, State::GameMenu, "", "and back");
    f.host_gone();
    expect(f, State::MainCoop, "ende", "the host is gone, whatever page is open");
    f.host_gone();
    expect(f, State::MainCoop, "", "only once");
}

SILVER_TEST_DATA(shell_pages) {
    GameData data(game_dir);
    ui::UiAssets assets(data);

    ui::GameMenu m(assets);
    m.open(ui::GameMenu::Mode::Pause, true);
    check(m.buttons().size() == 7 && m.buttons()[0].label() == "Weiter" && m.buttons()[5].label() == "Hauptmen\xFC",
          "Spielmenü: Weiter, Speichern, Laden, Koop, Optionen, Hauptmenü, Spiel beenden");
    check(press(m, 0).kind == ui::GameMenuAction::Resume, "Weiter");
    check(press(m, 1).kind == ui::GameMenuAction::Save, "Speichern");
    check(m.update(key(ui::kKeyEscape)).kind == ui::GameMenuAction::Resume, "Esc: weiter");
    check(press(m, 6).kind == ui::GameMenuAction::None && m.confirming(), "Beenden fragt nach");
    check(press(m, 0).kind == ui::GameMenuAction::Quit, "Ja: Beenden");
    m.open(ui::GameMenu::Mode::Pause, false);
    check(!m.buttons()[1].enabled() && press(m, 1).kind == ui::GameMenuAction::None, "Speichern gesperrt");
    m.open(ui::GameMenu::Mode::GameOver, false);
    check(m.buttons().size() == 3 && m.buttons()[0].label() == "Laden", "Gruppe besiegt: Laden, Hauptmenü, Beenden");

    std::vector<ui::SaveSlotView> slots(4);
    slots[1].used = true, slots[1].name = "Alt", slots[1].place = "Davids Haus";
    ui::SaveLoadPage p(assets);
    p.set_default_name("Davids Haus");
    p.open(ui::SaveLoadPage::Mode::Save, slots);
    check(p.selected() == 0 && p.editing() && p.name() == "Davids Haus",
          "Speichern: erster freier Platz, Name vorgeschlagen");
    p.update(ui::UiInput(), " 2");
    p.update(key(ui::kKeyBack));
    p.update(ui::UiInput(), "!");
    check(p.name() == "Davids Haus !", "Name tippen und Rücktaste: " + p.name());
    ui::SavePageAction a = p.update(key(ui::kKeyReturn));
    check(a.kind == ui::SavePageAction::Save && a.slot == 0 && a.name == "Davids Haus !",
          "Eingabe speichert auf Platz 1");
    p.update(key(ui::kKeyDown));
    check(p.selected() == 1 && p.name() == "Alt", "Pfeil abwärts: belegter Platz, Name übernommen");
    a = p.update(key(ui::kKeyReturn));
    check(a.kind == ui::SavePageAction::None, "belegter Platz fragt erst (REPLACE)");
    a = p.update(key(ui::kKeyReturn));
    check(a.kind == ui::SavePageAction::Save && a.slot == 1, "Ja: überschreiben");
    p.update(key(ui::kKeyDelete));
    a = p.update(key(ui::kKeyReturn));
    check(a.kind == ui::SavePageAction::Delete && a.slot == 1, "Entf löscht nach Rückfrage");
    check(p.update(key(ui::kKeyEscape)).kind == ui::SavePageAction::Back, "Esc: zurück");

    p.open(ui::SaveLoadPage::Mode::Load, slots);
    check(p.selected() == 1 && !p.editing(), "Laden: erster belegter Platz");
    a = p.update(key(ui::kKeyReturn));
    check(a.kind == ui::SavePageAction::Load && a.slot == 1, "Eingabe lädt");
    p.update(key(ui::kKeyUp));
    check(p.update(key(ui::kKeyReturn)).kind == ui::SavePageAction::None, "leerer Platz lädt nichts");
}

// Ablauf wie in der Ansicht, ohne Fenster: Neues Spiel, spielen, Speichern über das Spielmenü, Hauptmenü, Laden.
SILVER_TEST_DATA(shell_save_load_cycle) {
    GameData data(game_dir);
    SaveStore store(join_path(executable_dir(), "test_saves_shell"), 3);
    for (int i = 0; i < 3; ++i) store.remove(i);
    ShellFlow f;
    f.start(false);
    f.movie_finished();
    std::unique_ptr<GameSession> game;
    auto run = [&]() {
        for (const ShellFlow::Request& r : f.take_requests()) {
            if (r.kind == Kind::NewGame) {
                game.reset(new GameSession(data));
                game->new_game();
            } else if (r.kind == Kind::LoadGame) {
                SaveGame g = store.read(r.slot);
                std::unique_ptr<GameSession> s(new GameSession(data));
                load_session(*s, {g.session.data(), g.session.size()});
                game = std::move(s);
            } else if (r.kind == Kind::EndGame) {
                game.reset();
            }
        }
    };
    f.new_game();
    run();
    check(game && game->room().name == GameSession::kNewGameRoom, "Neues Spiel im Vorspiel (verdante/dockside)");
    check(!party_defeated(*game), "Gruppe lebt");
    for (int i = 0; i < 40; ++i) game->tick();  // vor dem ersten Gespräch des Vorspiels (Takt 53)
    f.escape();
    f.open_save();
    store.write(1, capture_save(*game, "Test"));
    f.saved();
    const uint64_t saved_hash = game->state_hash();
    f.resume();
    for (int i = 0; i < 40; ++i) game->tick();
    f.escape();
    f.main_menu();
    run();
    check(!game, "Hauptmenü: Spiel beendet");
    f.open_load();
    f.load(1);
    run();
    check(game && game->state_hash() == saved_hash && game->ticks() == 40,
          "geladen: Zustand wie beim Speichern (Takt " + std::to_string(game ? game->ticks() : -1) + ")");
    check(f.state() == State::Playing, "Spiel läuft nach dem Laden");
    store.remove(1);
}
