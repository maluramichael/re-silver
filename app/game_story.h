#pragma once
#include <memory>
#include <string>

#include "game/input.h"
#include "game/sinks.h"

namespace silver {

class Surface;
namespace game {
class GameSession;
}
namespace ui {
class UiAssets;
class WorldMap;
}  // namespace ui

// Handlung in der Ansicht (docs/module-handlung.md): Weltkarte über dem Spiel, Klickflächen (global_zone_type),
// Filme aus Skripten (die Spielschleife app/game_shell spielt sie über ShellFlow).

// Weltkarte (Handbuch S. 12: Taste M, nur besuchte Orte, Linksklick reist). Öffnet sich auch, wenn ein Skript
// show_map (11) ruft. Solange sie offen ist, läuft die Logik nicht.
class GameMapOverlay {
public:
    explicit GameMapOverlay(const ui::UiAssets& assets);
    ~GameMapOverlay();
    // true: Karte offen, die Eingabe gehört ihr (kein Takt in diesem Bild).
    bool update(const game::InputFrame& in, game::GameSession& g);
    bool is_open() const { return open_; }
    void set_key(int vk);  // Taste "Karte" (Karte #3386)
    void draw(Surface& s) const;

private:
    std::unique_ptr<ui::WorldMap> map_;
    bool open_ = false;
    int key_ = 'M';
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

}  // namespace silver
