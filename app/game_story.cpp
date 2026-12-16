#include "game_story.h"

#include <exception>

#include "core/log.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/story.h"
#include "gfx/surface.h"
#include "ui/ui_assets.h"
#include "ui/world_map.h"

namespace silver {

using namespace silver::game;

GameMapOverlay::GameMapOverlay(const ui::UiAssets& assets) {
    try {
        map_.reset(new ui::WorldMap(assets));
    } catch (const std::exception& e) {
        log_line("Weltkarte: %s", e.what());
    }
}

GameMapOverlay::~GameMapOverlay() = default;

void GameMapOverlay::set_key(int vk) {
    key_ = vk;
    if (map_) map_->set_close_key(vk);
}

bool GameMapOverlay::update(const InputFrame& in, GameSession& g) {
    if (!map_ || !g.has_room()) return false;
    if (!open_) {
        const bool asked = g.story().take_map_request();
        const bool key = in.ui.key(key_) && g.story().map_available() && !g.dialog().active();
        if (!asked && !key) return false;
        open_ = true;
        map_->set_visited(g.story().visited_places());
        log_line("Takt %lld: Weltkarte offen", (long long)g.ticks());
        return true;  // die Taste M dieses Bilds schließt nicht gleich wieder
    }
    const ui::MapAction a = map_->update(in.ui);
    if (a.kind == ui::MapAction::Close) {
        open_ = false;
    } else if (a.kind == ui::MapAction::Travel) {
        if (g.travel(a.location)) open_ = false;
    }
    return true;
}

void GameMapOverlay::draw(Surface& s) const {
    if (open_ && map_) map_->draw(s);
}

void story_click_zones(const InputFrame& in, GameSession& g) {
    if (!in.ui.left_pressed || in.ctrl || !g.has_room() || g.room().zones.empty() || g.dialog().blocks_input()) return;
    int bx = 0, by = 0;
    output_to_background(g, in, in.ui.mouse_x, in.ui.mouse_y, bx, by);
    const int type = zone_at(g, bx, by);
    if (type >= 0) g.story().click_zone(type);
}

}  // namespace silver
