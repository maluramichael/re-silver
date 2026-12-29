#include "game/game_session.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "assets/game_data.h"
#include "core/file.h"
#include "core/log.h"
#include "game/camp.h"
#include "game/char_history.h"
#include "game/char_script.h"
#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/game_api_impl.h"
#include "game/generators.h"
#include "game/magic.h"
#include "game/story.h"
#include "scene/room_scene.h"
#include "script/vm.h"

namespace silver::game {

namespace {

constexpr float kPi = 3.14159265358979f;

uint32_t global_index(const char* name) {
    for (uint32_t b = 0; b < GameVars::kGlobalCount; ++b) {
        const char* n = global_var_name(b);
        if (n && std::string(n) == name) return b;
    }
    return GameVars::kGlobalCount;
}

float dist_xz(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

float yaw_towards(const Vec3& from, const Vec3& to, float fallback) {
    const float dx = to.x - from.x, dz = to.z - from.z;
    if (std::fabs(dx) < 0.01f && std::fabs(dz) < 0.01f) return fallback;
    return std::atan2(dx, dz) * 180.0f / kPi;
}

void fnv(uint64_t& h, const void* p, size_t n) {
    const uint8_t* b = static_cast<const uint8_t*>(p);
    for (size_t i = 0; i < n; ++i) {
        h ^= b[i];
        h *= 1099511628211ull;
    }
}

void fnv_i(uint64_t& h, int64_t v) {
    fnv(h, &v, sizeof(v));
}
// What a guest may order: his own hero. The story, the selection and the dialogs belong to the host.
bool guest_may(Command::Kind k) {
    switch (k) {
        case Command::Kind::SelectHero:
        case Command::Kind::SelectAll:
        case Command::Kind::CycleHero:
        case Command::Kind::Talk:
        case Command::Kind::DialogNext:
        case Command::Kind::DialogAnswer:
        case Command::Kind::DialogHeroes:
        case Command::Kind::DialogClose:
            return false;
        default:
            return true;
    }
}

void fnv_f(uint64_t& h, float v) {
    fnv_i(h, int64_t(std::lround(double(v) * 16.0)));
}

}  // namespace

GameSession::GameSession(const GameData& data, Sinks sinks)
    : data_(data), sinks_(sinks), levels_(load_level_table(data)), chars_(data) {
    if (!sinks_.audio) sinks_.audio = &null_audio_;
    if (!sinks_.combat) {
        own_combat_.reset(new CombatSystem());
        sinks_.combat = own_combat_.get();
    }
    combat_ = dynamic_cast<CombatSystem*>(sinks_.combat);
    if (!sinks_.items) sinks_.items = &null_items_;
    if (!sinks_.dialog) sinks_.dialog = &null_dialog_;
    if (!sinks_.movie) sinks_.movie = &null_movie_;
    api_.reset(new GameApiImpl(*this));
    magic_.reset(new MagicSystem(*this));
    charscripts_.reset(new CharScripts(*this));
    generators_.reset(new Generators(*this));
    story_.reset(new Story(*this));
    camp_.reset(new Camp(*this));
    history_.reset(new CharHistory(*this));
    vm_.reset(new ScriptVm(*api_, vars_));
    dialog_.reset(new DialogRunner(*this));
    sinks_.combat->attach(*this);
}

GameSession::~GameSession() = default;

const std::map<uint32_t, uint64_t>& GameSession::unhandled_counts() const {
    return api_->counts();
}

const Actor* GameSession::actor(int32_t handle) const {
    auto it = actors_.find(handle);
    return it == actors_.end() ? nullptr : &it->second;
}

Actor* GameSession::find(int32_t handle) {
    auto it = actors_.find(handle);
    return it == actors_.end() ? nullptr : &it->second;
}

const Actor* GameSession::primary_actor() const {
    if (primary_ < 0 || primary_ >= int(party_.size())) return nullptr;
    return actor(party_[size_t(primary_)].handle);
}

void GameSession::set_viewport(const Viewport& v) {
    view_ = v;
    if (view_.width < 1) view_.width = 1;
    if (view_.height < 1) view_.height = 1;
    if (room_) update_camera(true);
}

// Raumzustände für ein neues Spiel aus levels.sct: die 15 Wörter nach dem Namen eines Raums liegen an den
// Versätzen 4 bis 60 seines Raumsatzes; scene_info_p zeigt vermutet genau auf diesen Satz. Beleg: Wort 2
// (Versatz 8 = room_state, gamevar.c) ist bei allen Räumen 1, und davhouse beginnt mit room_state 1 ("act1":
// David wird angelegt, Großvater, Musik dfight). Test game_new_game.
void GameSession::init_scene_fields() {
    for (const LevelZone& z : levels_.zones)
        for (const LevelRoom& r : z.rooms)
            for (uint32_t i = 0; i < 15; ++i)
                if (r.words[i]) vars_.set_scene_field(z.folder + "/" + r.folder, 4 * (i + 1), int32_t(r.words[i]));
    sinks_.items->lock_doors(vars_);
}

void GameSession::reset_state() {
    vm_.reset(new ScriptVm(*api_, vars_));
    room_.reset();
    actors_.clear();
    if (charscripts_) charscripts_->clear();
    if (generators_) generators_->clear();
    party_.clear();
    primary_ = 0;
    david_ = 0;
    next_handle_ = 1;
    next_handle_id_ = 1000;
    queue_.clear();
    room_anims_.clear();
    waypoints_.clear();
    teleports_.clear();
    room_memory_.clear();
    if (camp_) camp_->clear();
    if (history_) history_->clear();
    music_.clear();
    loop_sounds_.clear();
    tick_ = 0;
    local_timer_ = 0;
    force_scroll_ = false;
    input_system_ = 1;
    pending_room_.clear();
    waiting_exit_ = -1;
    room_changes_ = 0;
    handled_.clear();
    placeholder_.clear();
    api_->clear();
    api_->reset();
    dialog_->reset();
    vars_.clear();
    init_scene_fields();
    magic_->reset();
    sinks_.combat->attach(*this);  // Kampfzustand zurücksetzen
    story_->reset();
}

// Vorspiel ohne David (docs/module-handlung.md): dockside Zustand 1 legt Fuge, den Herzog, William, Soldaten und drei
// Frauen an, aber keinen Helden, und schickt am Ende per 230 nach davhouse; dort legt act1 David mit
// create_char("HDAVID") an (game_api_impl.cpp nimmt ihn dann als David in die Gruppe).
void GameSession::new_game() {
    reset_state();
    enter_room(kNewGameRoom, -1, true);
}

void GameSession::start_in(const std::string& room, int arrival_exit, int32_t state) {
    reset_state();
    Actor& d = create_actor("HDAVID", Vec3(), 0);
    d.hero = true;
    david_ = d.handle;
    party_.push_back({d.handle, true});
    primary_ = 0;
    if (state > 0) vars_.set_scene_field(room, GameVars::kRoomState, state);
    enter_room(room, arrival_exit, true);
}

void GameSession::debug_goto(const std::string& room, int32_t state) {
    SceneChange c;
    c.room = room;
    c.set_state = state > 0;
    c.state = state;
    c.why = "Werkzeug -goto";
    story_->perform(c);
}

void GameSession::debug_set_script_var(uint32_t word, int32_t value) {
    if (!vm_->loaded() || word >= vm_->data_words()) return;
    vm_->set_data_var(word, value);
    log_line("Takt %lld: Werkzeug: Datenwort %u des Raumskripts = %d", (long long)tick_, word, value);
}

void GameSession::finish_movie() {
    story_->finish_movie();
}

bool GameSession::travel(int place) {
    return story_->travel(place);
}

void GameSession::set_movie_sink(MovieSink* m) {
    sinks_.movie = m ? m : &null_movie_;
}

bool GameSession::can_talk(int32_t handle) const {
    return dialog_->can_talk(handle);
}

void GameSession::set_companions(const std::vector<int32_t>& handles) {
    std::vector<PartyMember> next;
    next.push_back({david_, true});
    for (int32_t h : handles) {
        Actor* a = find(h);
        if (!a || h == david_ || a->player || next.size() >= party_limit_) continue;
        a->hero = true;
        a->follow = 0;
        a->waypoints.clear();
        next.push_back({h, true});
    }
    for (const PartyMember& m : party_) {
        bool kept = false;
        for (const PartyMember& n : next) kept = kept || n.handle == m.handle;
        Actor* a = find(m.handle);
        if (a && a->player) {
            next.push_back(m);
            continue;
        }
        if (!kept && a) {
            a->hero = false;
            a->path.clear();
            a->path_index = 0;
        }
    }
    party_ = next;
    primary_ = 0;
    log_line("Takt %lld: Gefährtenwahl, Gruppe hat %zu Helden", (long long)tick_, party_.size());
}

int32_t GameSession::add_hero(const std::string& id) {
    if (own_heroes() >= party_limit_) return 0;
    const Actor* p = primary_actor();
    Vec3 pos = p ? p->position : Vec3();
    Actor& a = create_actor(id, pos, p ? p->yaw : 0);
    a.hero = true;
    const float off = 70.0f * float(party_.size());
    Vec3 g;
    if (room_ && room_->mesh.ground(pos + Vec3{off, 0, -off}, g)) a.position = g;
    join_party(a.handle, false);
    log_line("Gruppe: %s kommt dazu (%zu Helden)", id.c_str(), party_.size());
    return a.handle;
}

void GameSession::leave_party(int32_t handle) {
    const int32_t keep = primary_actor() ? primary_actor()->handle : 0;
    for (size_t i = 0; i < party_.size(); ++i)
        if (party_[i].handle == handle) {
            party_.erase(party_.begin() + std::ptrdiff_t(i));
            break;
        }
    primary_ = 0;
    for (size_t i = 0; i < party_.size(); ++i)
        if (party_[i].handle == keep) primary_ = int(i);
    if (!party_.empty()) party_[size_t(primary_)].selected = true;
}

Actor& GameSession::create_actor(const std::string& id, const Vec3& pos, float yaw, int32_t enemy_type,
                                 int32_t handle) {
    Actor a;
    a.handle = handle ? handle : GameApiImpl::kActorBase + 16 * next_handle_++;
    a.id = id;
    a.set = &chars_.get(id);
    // Figurnummer aus charstat.sct (engine/gamedata, David 65536), sonst eigene Nummer ab 1000 << 16.
    a.handle_id = a.set->char_handle > 0     ? a.set->char_handle
                  : a.set->folder == "david" ? 65536
                                             : int32_t(uint32_t(next_handle_id_++) << 16);
    a.stand_anim = a.set->stand;
    a.stand_frames = a.set->stand_frames;
    a.hp = a.hp_max = a.set->hp;
    a.mp = a.mp_max = a.set->mp;
    a.position = pos;
    a.yaw = yaw;
    set_anim(a, a.stand_anim, a.stand_frames, false);
    Actor& ref = actors_[a.handle] = a;
    // Die neue Figur wird script_object (belegt: 0x48a70c); spires/entrance verschließt so seine Truhe ohne Zuweisung.
    vars_.set_global(GameVars::kScriptObject, ref.handle);
    sinks_.combat->actor_created(ref.handle, enemy_type);
    if (is_foe(ref) || ref.prefix('f')) close_doors();
    if (enemy_type >= 0) sinks_.items->enemy_created(*this, ref.handle, enemy_type);
    return ref;
}

void GameSession::set_anim(Actor& a, const std::string& path, uint32_t frames, bool one_shot) {
    a.one_shot = one_shot;
    a.hold = false;
    if (a.anim == path && !one_shot) return;
    a.anim = path;
    a.anim_frames = frames ? frames : 1;
    a.frame = 0;
}

// Nur beim Betreten: am Ziel steht der Held im Gegenfeld und kommt erst nach dem Verlassen wieder zurück.
void GameSession::use_teleport(Actor& a, Vec3 before) {
    for (HeroTeleport& t : teleports_) {
        const auto inside = [&t](const Vec3& p) {
            const Vec3 d = p - t.pad;
            return d.x * d.x + d.y * d.y + d.z * d.z <= t.radius * t.radius;
        };
        if (t.targets.empty() || !inside(a.position) || inside(before)) continue;
        a.position = t.targets[t.next % t.targets.size()];
        t.next = uint32_t((t.next + 1) % t.targets.size());
        a.path.clear();
        a.path_index = 0;
        a.pending_unlock = -1;
        a.move_dir_active = false;
        return;
    }
}

float GameSession::speed(const Actor& a) const {
    const AnimationSet* body = a.body();
    if (!body) return (a.running ? 15.0f : 7.6f) * a.time_scale;
    return (a.running ? body->run_speed : body->walk_speed) * a.time_scale;
}

const AnimInfo* GameSession::char_anim(const Actor& a, const std::string& name) {
    if (!a.look) return chars_.anim(a.set ? a.set->folder : std::string(), name);
    const AnimInfo* info = chars_.anim(a.look->folder, name);
    return info && info->path.compare(0, 12, "chars/anims/") != 0 ? info : nullptr;
}

void GameSession::play_once(Actor& a, const AnimInfo& info) {
    set_anim(a, info.path, info.frames, true);
    a.state = ActorState::Action;
}

// In cutscenes and dialogs the script moves everybody, there the change does not take time (game/werewolf.cpp).
bool GameSession::held(const Actor& a) const {
    return a.hero && !enemies_paused() && sinks_.items && sinks_.items->hero_changing(*this, a);
}

bool GameSession::walk_to(Actor& a, const Vec3& target, bool straight) {
    if (held(a)) return false;
    a.path.clear();
    a.path_index = 0;
    a.ordered = false;
    a.fly = straight;
    a.one_shot = false;
    a.pending_unlock = -1;  // jeder neue Gehauftrag ersetzt den Befehl 6 der Exe (0x4b17d0 schreibt 1 darüber)
    if (straight || !room_ || room_->mesh.empty()) {
        a.path.push_back(target);
        return true;
    }
    NavPath p = room_->mesh.find_path(a.position, target);
    if (!p.found || p.points.empty()) return false;
    a.position = p.points.front();
    for (size_t i = 1; i < p.points.size(); ++i) a.path.push_back(p.points[i]);
    if (a.path.empty()) a.path.push_back(p.points.back());
    return true;
}

void GameSession::finish_path(Actor& a) {
    a.path.clear();
    a.path_index = 0;
    a.fly = false;
    if (a.pending_unlock >= 0) {  // am Schloss angekommen (belegt, 0x480cd0 -> 0x4aa340)
        const int e = a.pending_unlock;
        a.pending_unlock = -1;
        sinks_.items->unlock(*this, a.handle, e);
    }
    if (a.pending_exit >= 0) {
        const int e = a.pending_exit;
        a.pending_exit = -1;
        const RoomExit* ex = room_ ? room_->exit(e) : nullptr;
        if (story_->exit_redirected(a.handle)) {
            // 193 send_char_to_scene: der Ausgang führt in den Raum aus dem Skript, auch für Nebenfiguren (story.h)
        } else if (a.hero) {
            if (ex && !ex->target.empty() && pending_room_.empty()) {
                if (players_near(*ex))
                    use_exit(*ex);
                else
                    waiting_exit_ = e, waiting_hero_ = a.handle;
            }
        } else {
            a.gone = true;  // nach dem Takt entfernen (Figur hat den Raum verlassen)
        }
    }
}

void GameSession::stand(Actor& a) {
    set_anim(a, a.look ? a.look->stand : a.stand_anim, a.look ? a.look->stand_frames : a.stand_frames, false);
}

void GameSession::update_move_anim(Actor& a) {
    const AnimationSet* body = a.body();
    if (!body) return;
    if (a.moving()) {
        if (a.running && !body->run.empty())
            set_anim(a, body->run, body->run_frames, false);
        else if (!body->walk.empty())
            set_anim(a, body->walk, body->walk_frames, false);
        a.state = a.running ? ActorState::Running : ActorState::Walking;
    } else if (!a.one_shot) {
        stand(a);
        a.state = ActorState::Standing;
    } else {
        a.state = ActorState::Action;
    }
}

void GameSession::update_actor(Actor& a) {
    const Actor* lead = nullptr;
    float keep = 0;
    // Gefährten folgen dem primären Helden (Handbuch S. 6), Skriptfiguren über char_follow_char.
    if (a.dead || (combat_ && combat_->downed(a.handle)) || held(a)) {
        // Tote bewegen sich nicht; die Todesanimation bleibt auf ihrem letzten Bild (hold).
        a.path.clear();
        a.path_index = 0;
        a.move_dir_active = false;
    } else if (input_system_ != 1) {
        // Zwischenszene und Dialog: das Skript führt, niemand folgt von selbst (vermutet; gno/entouter schickt den
        // folgenden Großvater die Treppe hinauf und wartet auf ihn, während David unten stehen bleibt).
    } else if (a.engaged) {
        // Im Kampf führt CombatSystem die Figur (annähern, zurückweichen): kein Folgen, keine Streife.
    } else if (a.hero && !party_.empty() && !led_by_player(a.handle) && a.pending_exit < 0 &&
               (a.pending_unlock < 0 || a.path.empty())) {
        lead = actor(party_[size_t(primary_)].handle);
        int slot = 1;
        for (size_t i = 0; i < party_.size(); ++i)
            if (party_[i].handle == a.handle) slot = int(i) + 1;
        keep = 110.0f + 50.0f * float(slot);
    } else if (a.follow) {
        lead = actor(a.follow);
        keep = 120.0f;
    }
    if (lead && !a.move_dir_active) {
        const float d = dist_xz(a.position, lead->position);
        if (d > keep + 60.0f && (a.path.empty() || tick_ % 10 == 0)) {
            a.running = lead->running;
            walk_to(a, lead->position);
        } else if (d < keep && !a.path.empty()) {
            a.path.clear();
            a.path_index = 0;
        }
    } else if (!a.waypoints.empty() && a.path.empty() && !a.one_shot) {
        const int w = a.waypoints[a.waypoint_index % a.waypoints.size()];
        ++a.waypoint_index;
        if (w >= 0 && size_t(w) < waypoints_.size()) walk_to(a, waypoints_[size_t(w)]);
    }

    const Vec3 before = a.position;
    if (a.move_dir_active) {
        const float len = std::sqrt(a.move_dir.x * a.move_dir.x + a.move_dir.z * a.move_dir.z);
        if (len > 0.001f && room_) {
            const float k = speed(a) * std::min(1.0f, len) / len;
            Vec3 out;
            room_->mesh.slide(a.position, {a.move_dir.x * k, 0, a.move_dir.z * k}, out);
            a.yaw = yaw_towards(a.position, a.position + a.move_dir, a.yaw);
            a.position = out;
        }
    } else if (!a.path.empty()) {
        float step = speed(a);
        while (step > 0 && a.path_index < a.path.size()) {
            const Vec3 t = a.path[a.path_index];
            const Vec3 d = t - a.position;
            const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            a.yaw = yaw_towards(a.position, t, a.yaw);
            if (len <= step) {
                a.position = t;
                step -= len;
                ++a.path_index;
            } else {
                a.position = a.position + d * (step / len);
                step = 0;
            }
        }
        if (a.path_index >= a.path.size()) finish_path(a);
    }
    if (a.hero && !a.dead) use_teleport(a, before);

    update_move_anim(a);
    // Stehanimation ohne Schleifenkennzeichen (Truhe, flipopen): auf Bild 0 stehen bleiben (#3383).
    if (a.set && !a.look && !a.set->stand_loop && !a.one_shot && a.anim == a.stand_anim) a.frame = -a.time_scale;
    a.frame += a.time_scale;
    if (a.frame >= float(a.anim_frames)) {
        if (a.one_shot && a.hold) {
            a.frame = float(a.anim_frames) - 1.0f;
        } else if (a.one_shot) {
            a.one_shot = false;
            stand(a);
            a.state = ActorState::Standing;
        } else {
            a.frame = std::fmod(a.frame, float(a.anim_frames));
        }
    }
    a.move_dir_active = false;
}

void GameSession::apply(const Command& c) {
    Actor* p = find(hero_of(c.player));
    if (c.player && (input_system_ != 1 || !guest_may(c.kind))) return;  // not into a scene
    // Während eines Dialogs (Eingabesystem 4) bewegt der Spieler niemanden (docs/module-dialoge.md).
    if (dialog_->blocks_input() &&
        (c.kind == Command::Kind::MoveTo || c.kind == Command::Kind::MoveDir || c.kind == Command::Kind::UseExit ||
         c.kind == Command::Kind::Action || c.kind == Command::Kind::Talk))
        return;
    if (c.kind == Command::Kind::MoveTo || c.kind == Command::Kind::MoveDir || c.kind == Command::Kind::UseExit ||
        c.kind == Command::Kind::Stop) {
        if (!c.player) dialog_->cancel_talk();
        if (p && p->handle == waiting_hero_) waiting_exit_ = -1;
    }
    // Tote und bewusstlose Helden nehmen keine Befehle an.
    if (p && (p->dead || (combat_ && combat_->downed(p->handle)))) p = nullptr;
    switch (c.kind) {
        case Command::Kind::MoveTo:
            if (!p) break;
            p->pending_exit = -1;
            p->running = c.run;
            walk_to(*p, c.target);
            p->ordered = true;
            break;
        case Command::Kind::MoveDir:
            if (!p) break;
            p->pending_exit = -1;
            p->pending_unlock = -1;
            p->path.clear();
            p->path_index = 0;
            p->running = c.run;
            p->move_dir = {c.direction.x, 0, c.direction.z};
            p->move_dir_active = std::fabs(c.direction.x) + std::fabs(c.direction.z) > 0.001f;
            break;
        case Command::Kind::Stop:
            if (!p) break;
            p->path.clear();
            p->path_index = 0;
            p->pending_exit = -1;
            p->pending_unlock = -1;
            break;
        case Command::Kind::UseExit: {
            if (!p || !room_) break;
            const RoomExit* e = room_->exit(c.exit);
            if (!e) break;
            // Auch der Klick auf eine gesperrte Tür zählt (belegt, 0x4aa560): gno/screen3 lässt dann den Wächter
            // sprechen, rain/wiztower beginnt mit dem Horn.
            vars_.set_global(GameVars::kClickedDoor, c.exit);
            // Verschlossen: der Held geht ans Schloss und schließt erst dort auf (belegt, 0x4aa560, 0x4fe110). Durch
            // die Tür führt erst der nächste Klick; dazwischen läuft das Raumskript (verdante/firetree Skript 3).
            // Die Exe nimmt den ersten gewählten Helden mit Schlüssel, hier geht der primäre (eigene Regel).
            Vec3 lock;
            if (sinks_.items->unlock_point(*this, c.exit, lock)) {
                p->running = c.run;
                p->pending_exit = -1;
                if (!walk_to(*p, lock)) walk_to(*p, lock, true);
                p->pending_unlock = c.exit;
                break;
            }
            if (exit_blocked(c.exit)) {
                log_line("Takt %lld: Ausgang %d gesperrt", (long long)tick_, c.exit);
                break;
            }
            p->running = c.run;
            if (!walk_to(*p, e->walk_to)) walk_to(*p, e->walk_to, true);
            p->pending_exit = c.exit;
            break;
        }
        case Command::Kind::Action:
            if (p && c.has_point)
                sinks_.combat->attack_at(p->handle, c.target_actor, int(c.action), c.target);
            else if (p)
                sinks_.combat->attack(p->handle, c.target_actor, int(c.action));
            break;
        case Command::Kind::SelectHero:
            if (c.hero < 0 || c.hero >= int(own_heroes())) break;
            if (c.add) {
                PartyMember& m = party_[size_t(c.hero)];
                m.selected = !m.selected || c.hero == primary_;
            } else {
                for (size_t i = 0; i < own_heroes(); ++i) party_[i].selected = false;
                party_[size_t(c.hero)].selected = true;
                primary_ = c.hero;
            }
            break;
        case Command::Kind::SelectAll:
            for (PartyMember& m : party_) m.selected = true;
            break;
        case Command::Kind::CycleHero:
            for (size_t k = 1; k <= own_heroes(); ++k) {
                const size_t i = (size_t(primary_) + k) % own_heroes();
                if (party_[i].selected) {
                    primary_ = int(i);
                    break;
                }
            }
            break;
        case Command::Kind::Talk:
            dialog_->talk(c.target_actor);
            break;
        case Command::Kind::DialogNext:
            dialog_->next();
            break;
        case Command::Kind::DialogAnswer:
            dialog_->answer_question(c.yes);
            break;
        case Command::Kind::DialogHeroes:
            dialog_->choose_heroes(c.heroes);
            break;
        case Command::Kind::DialogClose:
            dialog_->close_trade();
            break;
        case Command::Kind::SelectOrb:
        case Command::Kind::CastSpell:
            if (p && sinks_.items && sinks_.items->hero_transformed(*this, *p)) break;
            magic_->apply(c);
            break;
        case Command::Kind::UseItem:
        case Command::Kind::GiveItem:
        case Command::Kind::DropItem:
        case Command::Kind::HoldSlot:
        case Command::Kind::PickUp:
        case Command::Kind::OpenChest:
        case Command::Kind::CancelPickUp:
            if (p) sinks_.items->order(*this, p->handle, c);
            break;
        case Command::Kind::SetShots:
            for (const PartyMember& m : party_) {
                const Actor* a = m.selected ? actor(m.handle) : nullptr;
                if (a && a->player == c.player && !(sinks_.items && sinks_.items->hero_transformed(*this, *a)))
                    sinks_.combat->set_auto_shots(m.handle, c.shots);
            }
            break;
        case Command::Kind::None:
            break;
    }
}

bool GameSession::strike_along(const Vec3& from, const Vec3& to) {
    if (!room_) return false;
    const ShotHit h = shot_hit(room_->data.geometry, room_->walk.plane_normals, from, to, [this](int exit) {
        const int32_t flags = door_flags(exit);
        return !(flags & 8) && (flags & (GameVars::kDoorLocked | GameVars::kDoorBlocked));
    });
    if (!h.hit) return false;
    if (h.kind >= 18 && h.kind <= 25) {
        static const uint32_t collision = global_index("global_collision_type");
        vars_.set_global(collision, h.kind);
        log_line("Takt %lld: Geschoss trifft Fläche %d (global_collision_type)", (long long)tick_, h.kind);
    }
    return true;
}

bool GameSession::exit_blocked(int exit) const {
    if (!room_) return true;
    const RoomExit* e = room_->exit(exit);
    if (!e || e->target.empty()) return true;
    const int32_t flags = door_flags(exit);
    if (!(flags & GameVars::kDoorOpen) || (flags & GameVars::kDoorBlocked)) return true;
    if (sinks_.items->exit_locked(*this, exit)) return true;  // Schloss aus door_key.sct (game/items_system.h)
    static const uint32_t b = global_index("door_restriction_p");
    const int32_t list = vars_.global(b);
    if (list && vm_->is_data_address(list)) {
        for (int i = 0; i < 16; ++i) {
            const int32_t v = vm_->read_word(list, i);
            if (v < 0) break;
            if (v == exit) return true;
        }
    }
    return false;
}

const std::string& GameSession::model_of(const Actor& a) const {
    static const std::string none;
    if (a.look) return a.look->model;
    const int32_t look = vars_.object_field(a.handle, GameVars::kObject, GameVars::kObjectLook);
    if (look)
        if (const GameDatabase* db = const_cast<CharacterLibrary&>(chars_).database())  // lädt nur beim ersten Mal
            for (const CharacterInfo& c : db->characters)
                if (c.handle == look && !c.model.empty()) return c.model;
    return a.set ? a.set->model : none;
}

void GameSession::update_camera(bool snap) {
    if (!room_) return;
    int tx = scroll_x_, ty = scroll_y_;
    if (force_scroll_) {
        if (const Actor* f = force_follow_ ? actor(force_follow_) : nullptr) {
            float px = 0, py = 0, depth = 0;
            if (room_->projection.project(f->position, px, py, depth)) {
                force_x_ = int(std::lround(px)) - view_.width / 2;
                force_y_ = int(std::lround(py)) - view_.height / 2;
            }
        }
        tx = force_x_;
        ty = force_y_;
    } else if (const Actor* p = primary_actor()) {
        float px = 0, py = 0, depth = 0;
        if (room_->projection.project(p->position, px, py, depth)) {
            tx = int(std::lround(px)) - view_.width / 2;
            ty = int(std::lround(py)) - view_.height * 11 / 20;
        }
    }
    auto clamp = [](int v, int room, int view) {
        if (room <= view) return (room - view) / 2;  // schmaler als die Sicht: mittig mit Rand
        return std::max(0, std::min(v, room - view));
    };
    tx = clamp(tx, room_->width, view_.width);
    ty = clamp(ty, room_->height, view_.height);
    if (snap) {
        scroll_x_ = tx;
        scroll_y_ = ty;
    } else {
        // Zwangsrollen 16 Pixel je Takt (eigene Wahl), sonst ein Viertel des Abstands.
        auto approach = [&](int cur, int target) {
            const int d = target - cur;
            if (d == 0) return cur;
            int step = force_scroll_ ? std::min(std::abs(d), 16) : std::max(1, std::abs(d) / 4);
            if (force_scroll_ && force_speed_) {
                // Bruchteile gleichmäßig über die Takte verteilen.
                const int64_t v = force_speed_;
                step = std::min(std::abs(d), int(((tick_ + 1) * v >> 16) - (tick_ * v >> 16)));
            }
            return cur + (d > 0 ? step : -step);
        };
        scroll_x_ = approach(scroll_x_, tx);
        scroll_y_ = approach(scroll_y_, ty);
    }
    const int window = force_speed_ ? 120 : 0;  // Fahrt (287, 288): Ziel im mittleren Fenster von 240 Pixeln
    if (force_scroll_ && std::abs(tx - scroll_x_) <= window && std::abs(ty - scroll_y_) <= window)
        force_scroll_ = false;
}

void GameSession::place_party(int arrival_exit) {
    if (!room_) return;
    Vec3 start, arrive;
    bool walk = false;
    Arrival arr;
    int e = arrival_exit;
    if (e < 0 && !room_->exits.empty()) e = room_->exits.front().exit;
    if (e >= 0 && find_arrival(room_->walk, e, arr)) {
        room_->mesh.ground(arr.start, start);
        room_->mesh.ground(arr.arrive, arrive);
        walk = arrival_exit >= 0;
        if (!walk) start = arrive;
    } else {
        Vec3 c;
        if (!largest_floor_center(room_->data.geometry, c)) c = Vec3();
        room_->mesh.ground(c, start);
        arrive = start;
    }
    const std::vector<int32_t> t = travellers();
    for (size_t i = 0; i < t.size(); ++i) {
        Actor* a = find(t[i]);
        if (!a) continue;
        a->path.clear();
        a->path_index = 0;
        a->pending_exit = -1;
        a->pending_unlock = -1;
        a->one_shot = false;
        a->move_dir_active = false;
        Vec3 p = start;
        if (i > 0) room_->mesh.ground(start + Vec3{-60.0f * float(i), 0, -60.0f * float(i)}, p);
        a->position = p;
        a->yaw = yaw_towards(start, arrive, a->yaw);
        if (i == size_t(primary_) && walk) walk_to(*a, arrive);
        if (a->player && walk) {  // nobody leads a guest away from the door
            Vec3 beside;
            const bool room = room_->mesh.ground(arrive + Vec3{80.0f * float(a->player), 0, 0}, beside);
            walk_to(*a, room ? beside : arrive);
        }
        update_move_anim(*a);
    }
}

// Wer den Raum mit wechselt: die Gruppe, dann die übrigen Figuren der Heldenliste (Actor::companion).
std::vector<int32_t> GameSession::travellers() const {
    std::vector<int32_t> t;
    t.reserve(actors_.size() + party_.size());
    for (const PartyMember& m : party_) t.push_back(m.handle);
    for (const auto& kv : actors_)
        if (!kv.second.hero && kv.second.companion() && !kv.second.dead && !kv.second.gone) t.push_back(kv.first);
    return t;
}

// Lage aus einem Skript-Raumwechsel (230): alle Helden an diese Lage (auf den Boden gelegt), Gefährten versetzt.
void GameSession::place_party_at(const Vec3& pos) {
    if (!room_) return;
    Vec3 start = pos, g;
    if (room_->mesh.ground(pos, g)) start = g;
    const std::vector<int32_t> t = travellers();
    for (size_t i = 0; i < t.size(); ++i) {
        Actor* a = find(t[i]);
        if (!a) continue;
        a->path.clear();
        a->path_index = 0;
        a->pending_exit = -1;
        a->pending_unlock = -1;
        a->one_shot = false;
        a->move_dir_active = false;
        Vec3 p = start;
        if (i > 0 && room_->mesh.ground(start + Vec3{-60.0f * float(i), 0, -60.0f * float(i)}, g)) p = g;
        a->position = p;
        update_move_anim(*a);
    }
}

void GameSession::enter_room(const std::string& name, int arrival_exit, bool place, const SceneChange* change) {
    // Fehlt der Zielraum (winter/turt Ausgang 1 führt nach winter/inturt, in levels.sct als gelöscht markiert), bleibt
    // es beim laufenden Raum, noch vor dessen Abschlussskript. Die Exe (0x4fec80, 0x4fdd40) verlangt dann die CD und
    // lässt sich nur noch beenden; das Spiel soll aber weiterlaufen (Karte 3501).
    if (room_ && !file_exists(data_.room_variant_pak(name, 0))) {
        log_line("Takt %lld: Raum %s fehlt, es bleibt bei %s", (long long)tick_, name.c_str(), room_->name.c_str());
        return;
    }
    if (room_ && vm_->loaded()) vm_->leave();
    if (room_) sinks_.audio->stop_room_sounds();
    waiting_exit_ = -1;
    loop_sounds_.clear();
    // 230: Zielzustand nach on_exit des alten Raums (vermutet; kein Fall in den Skripten, wo die Reihenfolge zählt).
    if (change && change->set_state) vars_.set_scene_field(name, GameVars::kRoomState, change->state);
    // Raumvariante (Raumfeld +4) beim Betreten: rep<n>.pak statt <raum>.pak (docs/module-handlung.md).
    std::unique_ptr<Room> next = load_room(data_, levels_, name, vars_.scene_field(name, 4));
    // Der Raumwechsel vergisst den angeklickten Ausgang (belegt, 0x4fe1d0): sonst hielte rain/wiztower den Anfangswert
    // 0 für einen Klick auf Ausgang 0.
    vars_.set_global(GameVars::kClickedDoor, -1);
    vars_.set_global(GameVars::kClickedCharacter, -1);
    vars_.set_global(GameVars::kOpenAllDoors, 0);
    // Neue VM je Raum: die alte zeigt auf das Skript des alten Raums.
    vm_.reset(new ScriptVm(*api_, vars_));
    if (room_) history_->leave(room_->name);
    room_ = std::move(next);
    const std::vector<int32_t> stay = travellers();
    for (auto it = actors_.begin(); it != actors_.end();) {
        if (std::find(stay.begin(), stay.end(), it->first) != stay.end())
            ++it;
        else
            it = actors_.erase(it);
    }
    sinks_.combat->room_entered();
    close_doors();
    generators_->clear();
    charscripts_->clear();
    room_anims_.clear();
    waypoints_.clear();
    teleports_.clear();
    magic_->leave_room();
    force_scroll_ = false;
    vars_.set_global(global_index("door_restriction_p"), 0);
    dialog_->enter_room(room_->name);
    // Jeder geladene Raum beginnt mit dem Spieler am Zug (Exe 0x4fec80 ruft vor Skript 0 set_input_system(1) über
    // 0x4f5fe0): gno/goingdwn wechselt den Raum mitten in der Zwischenszene, gno/boilarea setzt nichts zurück.
    input_system_ = 1;
    history_->enter(room_->name);
    if (place) {
        if (change && change->has_pos)
            place_party_at(change->pos);
        else
            place_party(change ? change->arrival : arrival_exit);
    }
    story_->entered(room_->name, change ? change->entry_door : arrival_exit);
    log_line("Raum %s betreten (Ankunft Ausgang %d%s%s), Variante %d, %zu Ausgänge, Takt %lld", name.c_str(),
             change ? change->arrival : arrival_exit, change ? ", " : "", change ? change->why.c_str() : "",
             room_->variant, room_->exits.size(), (long long)tick_);
    update_camera(true);
    if (room_->has_script) {
        vm_->load(room_->script, room_->name, room_->zone);
        update_control_char();
        vm_->enter();
    }
    camp_->populate();
    update_camera(true);
    ++room_changes_;
}

void GameSession::update_control_char() {
    if (const Actor* p = primary_actor()) vars_.set_global(GameVars::kControlChar, p->handle);
}

int64_t RoomAnim::pictures(int64_t tick) const {
    const double ms = double(tick - start_tick) * 1000.0 / kTicksPerSecond;
    const int64_t n = int64_t(ms / std::max(1.0, frame_ms)) + 1;
    return loop ? n : std::min<int64_t>(n, std::max(1, frames));
}

std::vector<const RoomAnim*> GameSession::room_anims_in_draw_order() const {
    std::vector<const RoomAnim*> order;
    order.reserve(room_anims_.size());
    for (const RoomAnim& r : room_anims_) order.push_back(&r);
    std::stable_sort(order.begin(), order.end(),
                     [](const RoomAnim* a, const RoomAnim* b) { return a->drawn_tick < b->drawn_tick; });
    return order;
}

// Steuersatz der Raumanimationen (RoomAnim::flag_ptr): solange Wort 0 gleich 0 ist, steht die Animation auf ihrem
// Bild, auch mitten im Ablauf (Exe 0x506f10; palace/s_room_2 hält so auf Bild 2 an), -1 meldet das Ende; Wort 1 ist das
// laufende Bild (Exe 0x506f10; palace/s_throne wartet auf Bild 49 von blood_a, rain/adesew02 auf 149).
void GameSession::update_room_anim_flags() {
    if (!vm_->loaded()) return;
    for (RoomAnim& r : room_anims_) {
        // Bit 0x40000000 hält die Animation an (Exe 0x506f10); Skripte setzen und löschen es über smack_object_p+2
        // (s_throne hält blood_a an, gno/boilarea startet so die Tür).
        if (vars_.object_field(r.handle, GameVars::kSmackObject, GameVars::kSmackFlags) & 0x40000000) {
            ++r.start_tick;
            continue;
        }
        const bool controlled = r.flag_ptr && vm_->is_data_address(r.flag_ptr);
        const int32_t v = controlled ? vm_->read_word(r.flag_ptr, 0) : 1;
        r.paused = v == 0;
        if (r.paused) {
            ++r.start_tick;
            continue;
        }
        if (r.pictures(tick_ + 1) != r.pictures(tick_)) r.drawn_tick = tick_ + 1;  // tick_ + 1: Stand nach diesem Takt
        if (!controlled) continue;
        const double ms = double(tick_ + 1 - r.start_tick) * 1000.0 / kTicksPerSecond;
        if (r.frames > 0 && r.frame_ms > 0 && vm_->is_data_address(r.flag_ptr + 4)) {
            const int64_t frame = int64_t(ms / r.frame_ms);
            vm_->write_word(r.flag_ptr, 1, int32_t(r.loop ? frame % r.frames : std::min<int64_t>(frame, r.frames - 1)));
        }
        if (r.loop || v == -1) continue;
        if (ms >= double(r.frames) * r.frame_ms) vm_->write_word(r.flag_ptr, 0, -1);
    }
}

void GameSession::tick() {
    // Film aus einem Skript oder Spielende: die Logik steht (kein Takt), bis die Ansicht finish_movie() ruft.
    if (!room_ || story_->waiting()) return;
    // Führt der Spieler, gilt CLICKED_DOOR nur für den Takt des Klicks: die Eingabe der Exe (0x4997d0) setzt es in
    // jedem Bild auf -1, bevor sie die Maus auswertet. Während Zwischenszene und Dialog bleibt es stehen. Sonst
    // begänne haven/h_cavext seine Szene an der dunklen Höhle endlos von vorn.
    if (input_system_ == 1) vars_.set_global(GameVars::kClickedDoor, -1);
    std::vector<Command> cmds;
    cmds.swap(queue_);
    for (const Command& c : cmds) apply(c);

    sinks_.combat->tick();
    charscripts_->tick();
    generators_->tick();
    for (auto& kv : actors_) update_actor(kv.second);
    update_waiting_exit();
    match_guest_levels();
    magic_->tick();
    for (auto it = actors_.begin(); it != actors_.end();) {
        if (!it->second.hero && it->second.gone)
            it = actors_.erase(it);
        else
            ++it;
    }

    dialog_->tick();
    if (combat_) combat_->boss_tick();  // nach dem Dialog, vor dem Raumskript

    static const uint32_t counter = global_index("scene_counter");
    static const uint32_t time = global_index("time");
    vars_.set_global(counter, vars_.global(counter) + 1);
    vars_.set_global(time, vars_.global(time) + 1);
    update_control_char();
    if (room_->has_script && vm_->loaded()) vm_->tick(1);
    update_room_anim_flags();
    update_doors();

    update_camera(false);
    ++tick_;
    sinks_.items->tick(*this);

    // Raumwechsel aus einem Skript (230, 193) geht einem Ausgang im selben Takt vor (game/story.h).
    if (story_->has_change()) {
        const SceneChange c = story_->take_change();
        pending_room_.clear();
        try {
            story_->perform(c);
        } catch (const std::exception& e) {
            log_line("Raumwechsel nach %s: %s", c.room.c_str(), e.what());
        }
    } else if (!pending_room_.empty()) {
        const std::string target = pending_room_;
        const int arrival = pending_arrival_;
        pending_room_.clear();
        try {
            enter_room(target, arrival, true);
        } catch (const std::exception& e) {
            log_line("Raumwechsel nach %s: %s", target.c_str(), e.what());
        }
    }
}

uint64_t GameSession::state_hash() const {
    uint64_t h = 1469598103934665603ull;
    if (room_) fnv(h, room_->name.data(), room_->name.size());
    fnv_i(h, tick_);
    fnv_i(h, scroll_x_);
    fnv_i(h, scroll_y_);
    fnv_i(h, primary_);
    for (const PartyMember& m : party_) {
        fnv_i(h, m.handle);
        fnv_i(h, m.selected);
    }
    for (const auto& kv : actors_) {
        const Actor& a = kv.second;
        fnv_i(h, a.handle);
        fnv(h, a.id.data(), a.id.size());
        fnv_f(h, a.position.x);
        fnv_f(h, a.position.y);
        fnv_f(h, a.position.z);
        fnv_f(h, a.yaw);
        fnv_f(h, a.frame);
        fnv_i(h, int(a.state));
        fnv_i(h, int64_t(a.path.size() - a.path_index));
        fnv(h, a.anim.data(), a.anim.size());
        fnv_i(h, a.hp);
        fnv_i(h, a.dead);
        fnv_i(h, a.mp);
        fnv_i(h, a.shield);
    }
    for (uint32_t b = 0; b < GameVars::kGlobalCount; ++b) fnv_i(h, vars_.global(b));
    fnv(h, music_.data(), music_.size());
    for (const RoomAnim& r : room_anims_) fnv(h, r.name.data(), r.name.size());
    fnv_i(h, int64_t(dialog_->hash()));
    fnv_i(h, input_system_);
    fnv_i(h, int64_t(magic_->state_hash()));
    fnv_i(h, int64_t(story_->hash()));
    fnv_i(h, doors_.frames);
    fnv_i(h, doors_.index);
    fnv_i(h, doors_.unreachable);
    fnv_i(h, doors_.open);
    if (room_) fnv_i(h, room_->variant);
    return h;
}

}  // namespace silver::game
