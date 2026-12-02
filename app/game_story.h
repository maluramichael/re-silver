#pragma once
#include <memory>
#include <string>

#include "game/input.h"
#include "game/sinks.h"

namespace silver {

class GameData;
class Surface;
class VideoView;
namespace game {
class GameSession;
}
namespace ui {
class UiAssets;
class WorldMap;
}  // namespace ui

// Handlung in der Ansicht (docs/module-handlung.md): Weltkarte über dem Spiel, Klickflächen (global_zone_type),
// Filme aus Skripten ohne Spielablauf (-game). Der Spielablauf (app/game_shell) spielt die Filme selbst über ShellFlow.

// Weltkarte (Handbuch S. 12: Taste M, nur besuchte Orte, Linksklick reist). Öffnet sich auch, wenn ein Skript
// show_map (11) ruft. Solange sie offen ist, läuft die Logik nicht.
class GameMapOverlay {
public:
    explicit GameMapOverlay(const ui::UiAssets& assets);
    ~GameMapOverlay();
    // true: Karte offen, die Eingabe gehört ihr (kein Takt in diesem Bild).
    bool update(const game::InputFrame& in, game::GameSession& g);
    bool is_open() const { return open_; }
    void draw(Surface& s) const;

private:
    std::unique_ptr<ui::WorldMap> map_;
    bool open_ = false;
};

// Klick auf eine Klickfläche des Raums: setzt global_zone_type (game/story.h). Vor dem Eingabeschema aufrufen; der
// Klick bleibt für das Schema (Gehen) erhalten.
void story_click_zones(const game::InputFrame& in, game::GameSession& g);

// Merkt Filme und Spielende aus der Logik (MovieSink), für Ansichten, die sie selbst abspielen.
class MovieRequests : public game::MovieSink {
public:
    void play_movie(const std::string& rel) override { movie = rel; }
    void game_completed() override { ended = true; }
    std::string movie;
    bool ended = false;
};

// Film aus einem Skript in -game: spielt ihn über VideoView, Esc, Leertaste oder Klick überspringt; danach
// GameSession::finish_movie(). Nach end_game spielt es den Abspann (ShellFlow::kEndMovie) und meldet finished.
class GameMovieOverlay {
public:
    explicit GameMovieOverlay(const GameData& data);
    ~GameMovieOverlay();
    // true: Film läuft (kein Takt, Bild vom Film). t: Wanduhr in Sekunden.
    bool update(const game::InputFrame& in, game::GameSession& g, double t);
    void draw(Surface& s) const;
    // Abspann nach end_game gezeigt.
    bool credits_done() const { return credits_done_; }

private:
    const GameData& data_;
    std::unique_ptr<VideoView> video_;
    std::string playing_;
    double start_ = 0;
    bool credits_ = false, credits_done_ = false;
};

}  // namespace silver
