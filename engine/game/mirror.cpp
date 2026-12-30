#include "game/mirror.h"

#include <exception>
#include <stdexcept>
#include <string>
#include <utility>

#include "core/log.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/save_access.h"
#include "game/state_bytes.h"
#include "game/story.h"

namespace silver::game {

// The lines stay out: the guest reads them from his own game, in his language.
void SaveAccess::write_dialog(StateWriter& w, const DialogRunner& d) {
    w.u8(uint8_t(d.phase_));
    if (!d.active()) return;
    w.str(d.folder_), w.str(d.script_.event), w.str(d.script_.trigger);
    w.i32(d.topic_), w.u32(uint32_t(d.step_));
    w.i64(d.line_start_), w.i32(d.speech_ticks_);
    w.str(d.speech_path_);
    w.i32(d.partner_);
    w.count(d.candidates_.size());
    for (const int32_t c : d.candidates_) w.i32(c);
}

void SaveAccess::read_dialog(StateReader& r, DialogRunner& d) {
    const uint8_t phase = r.u8();
    if (phase > uint8_t(DialogPhase::Trade)) throw std::runtime_error("Mirror: unknown phase of a dialog");
    d.phase_ = DialogPhase(phase);
    if (!d.active()) return;
    const std::string folder = r.str(), event = r.str(), trigger = r.str();
    const int32_t topic = r.i32();
    if (folder != d.folder_ || event != d.script_.event || trigger != d.script_.trigger || topic != d.topic_) {
        const DialogRunner::Source& source = folder == d.global_.folder ? d.global_ : d.room_;
        const DialogEvent* found = DialogRunner::find_event(source.dialog, event, trigger);
        d.script_ = ui::DialogScript();
        try {
            if (found && topic >= 0)
                d.script_ = ui::build_dialog(source.dialog, found->name, found->trigger, size_t(topic));
        } catch (const std::exception& e) {
            log_line("Koop: Dialog %s: %s", event.c_str(), e.what());  // another edition of the game
        }
        d.script_.event = event, d.script_.trigger = trigger;
        d.folder_ = folder, d.topic_ = topic;
    }
    d.step_ = r.u32();
    d.line_start_ = r.i64(), d.speech_ticks_ = r.i32();
    d.speech_path_ = r.str();
    d.partner_ = r.i32();
    d.candidates_.resize(r.count(4));
    for (int32_t& c : d.candidates_) c = r.i32();
}

std::vector<uint8_t> SaveAccess::mirror(const GameSession& s) {
    const std::vector<uint8_t> state = save(s, Purpose::Mirror);
    StateWriter w;
    w.count(state.size());
    w.bytes().insert(w.bytes().end(), state.begin(), state.end());
    write_dialog(w, *s.dialog_);
    w.str(s.story_->movie());
    w.i32(s.waiting_exit_);
    for (const auto& kv : s.actors_) w.b(kv.second.ordered);
    return std::move(w.bytes());
}

void SaveAccess::show(GameSession& s, ByteView state, int player) {
    StateReader r(state);
    const ByteView session = r.take(r.count());
    const int room_before = s.room_ ? s.room_changes_ : -1;
    const int x = s.scroll_x_, y = s.scroll_y_;
    load(s, session, Purpose::Mirror);
    read_dialog(r, *s.dialog_);
    s.story_->movie_ = r.str();
    s.waiting_exit_ = r.i32();
    for (auto& kv : s.actors_) kv.second.ordered = r.b();
    if (r.remaining() != 0) throw std::runtime_error("Mirror: data behind the state");

    for (size_t i = 0; i < s.party_.size(); ++i) {
        const Actor* a = s.actor(s.party_[i].handle);
        const bool own = a && a->player == player;
        s.party_[i].selected = own;
        if (own) s.primary_ = int(i);
    }
    const bool cut = room_before != s.room_changes_;
    if (!cut) s.scroll_x_ = x, s.scroll_y_ = y;  // his own view goes on from where it was
    s.update_camera(cut);
}

std::vector<uint8_t> mirror_session(const GameSession& s) {
    return SaveAccess::mirror(s);
}

void show_mirror(GameSession& s, ByteView state, int player) {
    SaveAccess::show(s, state, player);
}

void start_mirror_loops(const GameSession& s) {
    SaveAccess::start_loops(s);
}

}  // namespace silver::game
