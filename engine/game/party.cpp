// Co-op: the heroes of guests in the party of the host, and leaving a room together (docs/coop.md).
#include <algorithm>
#include <cmath>

#include "core/log.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "game/items_system.h"

namespace silver::game {

namespace {
constexpr float kTogether = 450.0f;  // about two bodies, so nobody has to stand on the threshold (own rule)

float dist_xz(const Vec3& a, const Vec3& b) {
    return std::hypot(a.x - b.x, a.z - b.z);
}
}  // namespace

size_t GameSession::own_heroes() const {
    return size_t(std::count_if(party_.begin(), party_.end(), [this](const PartyMember& m) {
        const Actor* a = actor(m.handle);
        return !a || !a->player;
    }));
}

void GameSession::join_party(int32_t handle, bool selected) {
    party_.insert(party_.begin() + std::ptrdiff_t(own_heroes()), PartyMember{handle, selected});
}

const Actor* GameSession::guest(int player) const {
    if (player <= 0) return nullptr;
    for (const PartyMember& m : party_)
        if (const Actor* a = actor(m.handle))
            if (a->player == player) return a;
    return nullptr;
}

int32_t GameSession::hero_of(int player) const {
    const Actor* a = player ? guest(player) : primary_actor();
    return a ? a->handle : 0;
}

bool GameSession::led_by_player(int32_t handle) const {
    const Actor* a = actor(handle);
    return a && (a->player || handle == hero_of(0));
}

int32_t GameSession::add_guest(int player, const std::string& id) {
    const Actor* host = primary_actor();
    if (player <= 0 || guest(player) || !room_ || !host) return 0;
    const Vec3 at = host->position;
    const float yaw = host->yaw;
    // create_actor makes the new figure script_object, which only a script may change.
    const int32_t script_object = vars_.global(GameVars::kScriptObject);
    Actor& a = create_actor(id, at, yaw);
    vars_.set_global(GameVars::kScriptObject, script_object);
    a.hero = true;
    a.player = player;
    // A number of his own: the scripts must not take him for the companion of the same shape.
    a.handle_id = int32_t(uint32_t(next_handle_id_++) << 16);
    Vec3 ground;
    const float off = 80.0f * float(player);
    if (room_->mesh.ground(at + Vec3{off, 0, -off}, ground) && room_->mesh.find_path(at, ground).found)
        a.position = ground;
    party_.push_back({a.handle, true});
    log_line("Takt %lld: Koop: Spieler %d führt %s", (long long)tick_, player, id.c_str());
    return a.handle;
}

void GameSession::remove_guest(int player) {
    const Actor* a = guest(player);
    if (!a) return;
    const int32_t handle = a->handle;
    const Actor* heir = party_.front().handle != handle ? actor(party_.front().handle) : nullptr;
    if (heir) sinks_.items->hand_over(ItemSystem::hero_key(*a), ItemSystem::hero_key(*heir));
    drop_guest(handle);
    log_line("Takt %lld: Koop: Spieler %d geht", (long long)tick_, player);
}

void GameSession::drop_guest(int32_t handle) {
    leave_party(handle);
    actors_.erase(handle);
    if (waiting_hero_ == handle) waiting_exit_ = -1;
}

int32_t GameSession::revive_guest(int player) {
    const Actor* a = guest(player);
    if (!a || !a->dead) return 0;
    const std::string id = a->id;
    drop_guest(a->handle);
    return add_guest(player, id);
}

void GameSession::remove_guests() {
    std::vector<int> players;
    for (const PartyMember& m : party_)
        if (const Actor* a = actor(m.handle))
            if (a->player) players.push_back(a->player);
    for (const int p : players) remove_guest(p);
}

void GameSession::use_exit(const RoomExit& exit) {
    pending_room_ = exit.target;
    pending_arrival_ = exit.target_exit;
    waiting_exit_ = -1;
}

bool GameSession::players_near(const RoomExit& exit) const {
    if (own_heroes() == party_.size()) return true;
    return std::all_of(party_.begin(), party_.end(), [&](const PartyMember& m) {
        const Actor* a = actor(m.handle);
        if (!a || !led_by_player(m.handle) || a->dead || (combat_ && combat_->downed(m.handle))) return true;
        return dist_xz(a->position, exit.walk_to) <= kTogether;
    });
}

void GameSession::update_waiting_exit() {
    if (waiting_exit_ < 0) return;
    const RoomExit* exit = room_->exit(waiting_exit_);
    const Actor* first = actor(waiting_hero_);
    const bool stands = first && !first->dead && !first->moving();
    if (!exit || !stands || input_system_ != 1 || exit_blocked(waiting_exit_))
        waiting_exit_ = -1;
    else if (pending_room_.empty() && players_near(*exit))
        use_exit(*exit);
}

// The scripts raise the levels of the heroes they know, a guest follows the first of them.
void GameSession::match_guest_levels() {
    constexpr uint32_t kLevel = 4;  // in character_stats_p
    if (own_heroes() == party_.size() || !combat_) return;
    const Actor* first = actor(party_.front().handle);
    if (!first || first->player || sinks_.items->hero_transformed(*this, *first)) return;
    const int32_t level = vars_.object_field(first->handle, GameVars::kCharacterStats, kLevel);
    for (const PartyMember& m : party_) {
        const Actor* a = actor(m.handle);
        if (a && a->player && !a->dead && !sinks_.items->hero_transformed(*this, *a) &&
            vars_.object_field(a->handle, GameVars::kCharacterStats, kLevel) < level)
            combat_->set_level(a->handle, level);
    }
}

}  // namespace silver::game
