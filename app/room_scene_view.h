#pragma once
#include <memory>
#include <string>
#include <vector>

namespace silver {

class GameData;
class Surface;
class Window;

// Raum mit Figuren (Meilenstein 3, engine/scene/room_scene.h):
//   silver.exe -room gno/boilarea -actor chars/david/david.chr[:anim[:x,z[:grad[:waffe[@knoten]]]]] [-actor ...]
// anim: Pfad unter silver/ oder nur Dateiname (dann im Ordner des CHR, sonst in chars/anims). Ohne Lage steht die
// Figur in der Mitte der größten sichtbaren Bodenfläche (RoomScene::default_position); die Höhe kommt immer aus der Bodenfläche unter (x, z). waffe: CHR,
// das am Knoten hängt (Vorgabe 39, Davids rechte Hand), z. B. chars/daveswrd/daveswrd.chr.
// Ohne -scroll wird der Ausschnitt auf die erste Figur gelegt. Pfeile scrollen, Tab schaltet die Verdeckung durch
// den Hintergrund aus und an (Vergleich).
class RoomSceneView {
public:
    RoomSceneView(const GameData& data, const std::string& room, const std::vector<std::string>& actors,
                  int scroll_x, int scroll_y);
    ~RoomSceneView();

    void update(const Window* win, double t);
    void draw(Surface& s);

private:
    struct State;
    std::unique_ptr<State> st_;
};

}  // namespace silver
