#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "assets/model.h"
#include "scene/effects_sprite.h"
#include "scene/room_scene.h"

namespace silver {

class GameData;
class Surface;

namespace game {
class GameSession;
struct Actor;
}  // namespace game

// Darstellung der Magie und der Raumeffekte im Spiel (-game): liest den Zustand von game::MagicSystem und zeichnet
// ihn mit engine/scene/effects_* in die Raumszene (docs/module-magie.md, Abschnitt Darstellung).
class MagicView {
public:
    explicit MagicView(const GameData& data);
    ~MagicView();

    // Figur ausgeblendet (Effektskript Befehl 13 ab Stufe 4; der Rasterer kennt keine Durchsicht, eigene Wahl)?
    bool hidden(const game::GameSession& g, const game::Actor& a) const;
    // Geschossmodelle (extra.sct, chars/items/<name>.chr) als Figuren ohne Schatten in die Szene.
    void add_models(const game::GameSession& g, std::vector<SceneActor>& list);
    // Nach RoomScene::draw: Lichtstufe, Bildeffekte, Teilchen, Blitzstrahlen.
    EffectStats draw(Surface& s, const RoomScene& scene, const game::GameSession& g);

private:
    struct ModelFile {
        std::vector<uint8_t> bytes;
        Model model;
    };
    const Model* model(const std::string& rel);

    const GameData& data_;
    EffectSprites sprites_;
    std::map<std::string, std::unique_ptr<ModelFile>> models_;
};

}  // namespace silver
