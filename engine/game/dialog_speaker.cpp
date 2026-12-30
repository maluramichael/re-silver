#include "game/dialog_speaker.h"

#include <cctype>

#include "game/dialog_codes.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "gamedata/game_database.h"
#include "script/game_vars.h"
#include "ui/ui_assets.h"

namespace silver::game {

namespace {

// Last digit of a name, 0 without one. Marks behind it ("hgrandad.") do not count.
int number_of(const std::string& name) {
    const size_t end = name.find_last_not_of(".!*");
    if (end == std::string::npos || !std::isdigit(static_cast<unsigned char>(name[end]))) return 0;
    return name[end] - '0';
}

}  // namespace

const Actor* find_speaker(const GameSession& g, const std::string& speaker) {
    if (speaker.empty()) return nullptr;
    const int number = number_of(speaker);
    std::string name = speaker;
    if (std::isdigit(static_cast<unsigned char>(name.back()))) name.pop_back();
    for (const auto& [handle, actor] : g.actors())
        if (!actor.gone && number_of(actor.id) == number && ui::equals_nocase(dialog_name_for(actor.id, {}), name))
            return &actor;
    return nullptr;
}

std::optional<ui::SpeakerLook> speaker_look(const GameSession& g, const std::string& speaker) {
    const Actor* actor = find_speaker(g, speaker);
    const NameOverride* given = actor ? g.dialog().name_override(actor->handle) : nullptr;
    if (!given) return std::nullopt;
    return ui::SpeakerLook{given->name, given->portrait};
}

bool speaker_anchor(const GameSession& g, const std::string& speaker, ui::SpeakerAnchor& out) {
    const Actor* actor = g.has_room() ? find_speaker(g, speaker) : nullptr;
    if (!actor) return false;
    // The original takes the box around the drawn faces (0x4a1c50), here the height of the figure stands for it.
    const float height =
        actor->set && actor->set->info && actor->set->info->height > 0 ? actor->set->info->height : 230.0f;
    const CameraProjection& camera = g.room().projection;
    float x = 0, feet = 0, head_x = 0, head = 0, depth = 0;
    if (!camera.project(actor->position, x, feet, depth)) return false;
    if (!camera.project(actor->position + Vec3{0, height, 0}, head_x, head, depth)) return false;
    // A wider picture shows the interface in its middle.
    out.x = int(x) - g.scroll_x() - (g.viewport().width - 640) / 2;
    out.top = int(head) - g.scroll_y();
    out.bottom = int(feet) - g.scroll_y();
    out.outro = g.vars().global(GameVars::kOutroActive) != 0;
    return true;
}

}  // namespace silver::game
