#pragma once
#include <memory>
#include <string>

namespace silver {

class GameData;
class Surface;
class Window;

// Ansicht einer Figur (Meilenstein 3): silver.exe -model chars/david/david.chr [-anim chars/david/stdstill.anm].
// Pfeiltasten links/rechts drehen um die Hochachse, auf/ab neigen. Farben aus fixed.pal (docs/module-figuren.md).
class ModelView {
public:
    ModelView(const GameData& data, const std::string& model_rel, const std::string& anim_rel, float yaw_deg = 0);
    ~ModelView();

    // Tasten auswerten und das Bild für die Zeit t (Sekunden seit Start) zeichnen.
    void update(const Window* win, double t);
    void draw(Surface& s);

private:
    struct State;
    std::unique_ptr<State> st_;
};

}  // namespace silver
