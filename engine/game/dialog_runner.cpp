#include "game/dialog_runner.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

#include "assets/game_data.h"
#include "audio/sound_table.h"
#include "audio/wave.h"
#include "core/file.h"
#include "core/log.h"
#include "game/camp.h"
#include "game/game_session.h"
#include "script/game_vars.h"

namespace silver::game {

namespace {

std::string trim_upper(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    std::string out = s.substr(a, b - a);
    for (char& c : out) c = char(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

bool starts_with(const std::string& s, const char* p) {
    return s.compare(0, std::char_traits<char>::length(p), p) == 0;
}

float dist_xz(const Vec3& a, const Vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

float yaw_to(const Vec3& from, const Vec3& to, float fallback) {
    const float dx = to.x - from.x, dz = to.z - from.z;
    if (std::fabs(dx) < 0.01f && std::fabs(dz) < 0.01f) return fallback;
    return std::atan2(dx, dz) * 180.0f / 3.14159265358979f;
}

uint32_t global_index(const char* name) {
    for (uint32_t b = 0; b < GameVars::kGlobalCount; ++b) {
        const char* n = global_var_name(b);
        if (n && std::string(n) == name) return b;
    }
    return GameVars::kGlobalCount;
}

void fnv(uint64_t& h, int64_t v) {
    for (int i = 0; i < 8; ++i) {
        h ^= uint8_t(v >> (8 * i));
        h *= 1099511628211ull;
    }
}

void fnv_s(uint64_t& h, const std::string& s) {
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ull;
    }
}

bool load_eng(const GameData& data, const std::string& rel, Dialog& out) {
    const std::string path = data.path(rel);
    if (!file_exists(path)) return false;
    try {
        std::vector<uint8_t> b = read_file(path);
        out = parse_dialog({b.data(), b.size()});
        return true;
    } catch (const std::exception& e) {
        log_line("Dialog: %s: %s", rel.c_str(), e.what());
        return false;
    }
}

}  // namespace

const char* phase_name(DialogPhase p) {
    switch (p) {
        case DialogPhase::None:
            return "kein Dialog";
        case DialogPhase::Line:
            return "Zeile";
        case DialogPhase::Break:
            return "Pause";
        case DialogPhase::Question:
            return "Frage";
        case DialogPhase::ChooseHeroes:
            return "Gefährtenwahl";
        case DialogPhase::Trade:
            return "Händler";
    }
    return "?";
}

DialogRunner::DialogRunner(GameSession& s) : s_(s) {
    try {
        codes_ = load_dialog_codes(s.data());
    } catch (const std::exception& e) {
        log_line("Dialog: Kürzel aus charstat.sct fehlen: %s", e.what());
    }
    global_.folder = "global/global";
    global_.loaded = load_eng(s.data(), "levels/global/global/global.eng", global_.dialog);
}

DialogRunner::~DialogRunner() = default;

void DialogRunner::reset() {
    stop_speech();
    phase_ = DialogPhase::None;
    script_ = ui::DialogScript();
    topics_.clear();
    char_triggers_.clear();
    room_trigger_ = "NULL";
    step_ = 0;
    break_ = 0;
    missed_ = false;
    answer_ = -1;
    saved_input_ = 1;
    serial_ = 0;
    candidates_.clear();
    partner_ = 0;
    pending_talk_ = 0;
    next_speech_ = 1;
    history_.clear();
}

void DialogRunner::enter_room(const std::string& room) {
    if (active()) finish();
    missed_ = false;
    pending_talk_ = 0;
    topics_.clear();
    char_triggers_.clear();
    room_trigger_ = "NULL";
    room_ = Source();
    room_.folder = room;
    const std::string leaf = room.substr(room.find_last_of('/') + 1);
    room_.loaded = load_eng(s_.data(), "levels/" + room + "/" + leaf + ".eng", room_.dialog);
}

const DialogEvent* DialogRunner::find_event(const Dialog& d, const std::string& event, const std::string& trigger) {
    const std::string e = trim_upper(event), t = trim_upper(trigger);
    for (const DialogEvent& ev : d.events)
        if (trim_upper(ev.name) == e && (t.empty() || trim_upper(ev.trigger) == t)) return &ev;
    return nullptr;
}

const DialogRunner::Source* DialogRunner::source_for(const std::string& event, const std::string& trigger) const {
    if (room_.loaded && find_event(room_.dialog, event, trigger)) return &room_;
    if (global_.loaded && find_event(global_.dialog, event, trigger)) return &global_;
    return nullptr;
}

std::string DialogRunner::key(const std::string& event, const std::string& trigger) const {
    return trim_upper(event) + ":" + trim_upper(trigger);
}

const ui::DialogStep* DialogRunner::line() const {
    if (phase_ == DialogPhase::None || phase_ == DialogPhase::Break || step_ >= script_.steps.size()) return nullptr;
    const ui::DialogStep& st = script_.steps[step_];
    return st.kind == ui::DialogStep::Line ? &st : nullptr;
}

int32_t DialogRunner::speech_duration(const std::string& rel) {
    auto it = durations_.find(rel);
    if (it != durations_.end()) return it->second;
    int32_t ticks = 0;
    const std::string path = s_.data().path(rel);
    if (file_exists(path)) {
        try {
            MappedFile f(path);
            const WaveInfo w = WaveInfo::parse(f.view());
            ticks = int32_t(std::ceil(w.seconds() * kTicksPerSecond));
        } catch (const std::exception& e) {
            log_line("Dialog: Sprache %s: %s", rel.c_str(), e.what());
        }
    }
    durations_[rel] = ticks;
    return ticks;
}

// ---------------------------------------------------------------------------------------------------------
// Ablauf

bool DialogRunner::hint() const {
    return active() && trim_upper(script_.event) == "SYSTEM";
}

bool DialogRunner::start(const std::string& event, const std::string& trigger) {
    const Source* src = source_for(event, trigger);
    if (!src) {
        log_line("Takt %lld: Dialog %s:%s fehlt in der ENG", (long long)s_.ticks(), event.c_str(), trigger.c_str());
        return false;
    }
    if (active()) {
        log_line("Takt %lld: Dialog %s beendet, %s beginnt", (long long)s_.ticks(), script_.event.c_str(),
                 event.c_str());
        finish();
    }
    const DialogEvent* ev = find_event(src->dialog, event, trigger);
    int32_t topic = 0;
    auto it = topics_.find(key(event, trigger));
    if (it != topics_.end()) topic = it->second;
    try {
        script_ = ui::build_dialog(src->dialog, ev->name, ev->trigger, size_t(std::max(0, topic)));
    } catch (const std::exception& e) {
        log_line("Dialog %s: %s", event.c_str(), e.what());
        return false;
    }
    folder_ = src->folder;
    topic_ = topic;
    saved_input_ = s_.input_system_;
    if (trim_upper(script_.event) != "SYSTEM") s_.input_system_ = 4;
    break_ = 0;
    step_ = 0;
    phase_ = DialogPhase::Line;
    ++serial_;
    history_.push_back("start " + script_.event + ":" + script_.trigger + " " + script_.topic);
    log_line("Takt %lld: Dialog %s:%s Thema %s (%zu Schritte)", (long long)s_.ticks(), script_.event.c_str(),
             script_.trigger.c_str(), script_.topic.c_str(), script_.steps.size());
    s_.sinks_.dialog->dialog_started(script_.event, script_.trigger, script_.topic);
    enter_step();
    return true;
}

// The Russian GOG release lacks DVDWIT:NULL in gno/entrance, on the main story path: the room script waits for its
// BREAK1 with the input locked. So a dialog a script asks for and the ENG does not have answers the next 109 with 1,
// once, and the scene goes on without the lines. The exe has no such rule (its lookup at 0x49df10 matches event and
// trigger exactly), so the original should stop there too (read from the code, not observed).
void DialogRunner::script_start(const std::string& event, const std::string& trigger) {
    missed_ = !start(event, trigger);
}

// 109, exe 0x49e980: 0 without a dialog, n at a BREAKn, else a number no script waits for (64).
int32_t DialogRunner::script_break() {
    if (active()) return phase_ == DialogPhase::Break ? break_ : 64;
    const int32_t once = missed_ ? 1 : 0;
    missed_ = {};
    return once;
}

void DialogRunner::enter_step() {
    stop_speech();
    candidates_.clear();
    while (step_ < script_.steps.size()) {
        const ui::DialogStep& st = script_.steps[step_];
        if (st.kind == ui::DialogStep::Action) {
            const std::string a = trim_upper(st.name);
            ++step_;
            if (starts_with(a, "BREAK")) {
                break_ = std::atoi(a.c_str() + 5);
                phase_ = DialogPhase::Break;
                s_.input_system_ = saved_input_;
                ++serial_;
                history_.push_back(a);
                s_.sinks_.dialog->dialog_break(break_);
                return;
            }
            // INTERUPT, INTERUPn: die vorige Zeile wird unterbrochen (vermutet, siehe finish_line); sonst nichts.
            if (!starts_with(a, "INTERUP"))
                log_line("Dialog %s: unbekannte Aktion %s", script_.event.c_str(), a.c_str());
            continue;
        }
        phase_ = DialogPhase::Line;
        line_start_ = s_.ticks();
        speech_path_.clear();
        speech_ticks_ = 0;
        const std::string rel = speech_file(folder_, st.name);
        const int32_t d = speech_enabled_ ? speech_duration(rel) : 0;
        if (d > 0) {
            speech_path_ = rel;
            speech_ticks_ = d;
            speech_handle_ = kSpeechBase + next_speech_++;
            s_.sinks_.audio->play_speech(speech_handle_, rel);
        }
        ++serial_;
        history_.push_back(st.name);
        s_.sinks_.dialog->dialog_line(st.name, st.speaker, speech_path_);
        return;
    }
    finish();
}

void DialogRunner::finish_line() {
    if (phase_ != DialogPhase::Line || step_ >= script_.steps.size()) return;
    stop_speech();
    const ui::DialogStep& st = script_.steps[step_];
    switch (st.prompt) {
        case '?':
            phase_ = DialogPhase::Question;
            ++serial_;
            return;
        case '+': {
            // Helden im Raum außer David (Handbuch S. 15: "The portraits of those heroes present are displayed").
            candidates_.clear();
            for (const auto& kv : s_.actors()) {
                const Actor& a = kv.second;
                if (a.enemy || a.player || a.handle == s_.david()) continue;
                const std::string c = code_of(a);
                if (is_hero_code(c) && c != "DVD") candidates_.push_back(a.handle);
            }
            phase_ = DialogPhase::ChooseHeroes;
            ++serial_;
            return;
        }
        case '$':
            phase_ = DialogPhase::Trade;
            ++serial_;
            return;
        default:
            ++step_;
            enter_step();
    }
}

void DialogRunner::finish() {
    stop_speech();
    const std::string ev = script_.event;
    // Ein Hinweis hat das Eingabesystem nicht angefasst; was das Skript inzwischen gesetzt hat, bleibt.
    if (!hint()) s_.input_system_ = saved_input_;
    phase_ = DialogPhase::None;
    candidates_.clear();
    partner_ = 0;
    ++serial_;
    history_.push_back("ende " + ev);
    log_line("Takt %lld: Dialog %s beendet", (long long)s_.ticks(), ev.c_str());
    s_.sinks_.dialog->dialog_ended(ev);
}

void DialogRunner::abort() {
    if (!active()) return;
    const int32_t input = s_.input_system_;
    finish();
    s_.input_system_ = input;
}

void DialogRunner::stop_speech() {
    if (speech_handle_) s_.sinks_.audio->stop_sound(speech_handle_);
    speech_handle_ = 0;
}

void DialogRunner::tick() {
    if (pending_talk_) {
        const Actor* npc = s_.actor(pending_talk_);
        const Actor* p = s_.primary_actor();
        if (!npc || !p || active()) {
            // Ein Skript hat inzwischen einen Dialog begonnen (burntedg: der Bürgermeister spricht zuerst): der Held
            // bleibt stehen, statt in die Figur hineinzulaufen.
            pending_talk_ = 0;
            if (Actor* h = p ? s_.find(p->handle) : nullptr) h->path.clear(), h->path_index = 0;
        } else if (dist_xz(p->position, npc->position) <= kTalkDistance || p->path.empty()) {
            begin_talk();
        }
    }
    if (phase_ != DialogPhase::Line || !auto_advance_ || speech_ticks_ <= 0 || hint()) return;
    // Vor INTERUPT keine Pause (vermutet: der nächste Sprecher fällt ins Wort).
    int pause = kPauseTicks;
    if (step_ + 1 < script_.steps.size() && script_.steps[step_ + 1].kind == ui::DialogStep::Action &&
        starts_with(trim_upper(script_.steps[step_ + 1].name), "INTERUP"))
        pause = 0;
    if (s_.ticks() - line_start_ >= int64_t(speech_ticks_) + pause) finish_line();
}

void DialogRunner::resume() {
    if (phase_ != DialogPhase::Break) return;
    saved_input_ = s_.input_system_;
    s_.input_system_ = 4;
    phase_ = DialogPhase::Line;
    history_.push_back("weiter");
    enter_step();
}

int32_t DialogRunner::load_next(const std::string& event, const std::string& trigger) {
    const Source* src = source_for(event, trigger);
    const DialogEvent* ev = src ? find_event(src->dialog, event, trigger) : nullptr;
    int32_t& t = topics_[key(event, trigger)];
    const int32_t last = ev && !ev->topics.empty() ? int32_t(ev->topics.size()) - 1 : 0;
    t = std::min(t + 1, last);
    return t;
}

void DialogRunner::load_by_number(const std::string& event, const std::string& trigger, int32_t n) {
    topics_[key(event, trigger)] = std::max(0, n);
}

void DialogRunner::set_room_trigger(const std::string& trigger) {
    room_trigger_ = trigger.empty() ? std::string("NULL") : trim_upper(trigger);
}

void DialogRunner::set_char_trigger(int32_t actor, const std::string& trigger) {
    if (trigger.empty())
        char_triggers_.erase(actor);
    else
        char_triggers_[actor] = trim_upper(trigger);
}

// ---------------------------------------------------------------------------------------------------------
// Spielerseite

std::string DialogRunner::code_of(const Actor& a) const {
    return codes_.code_for(dialog_name_for(a.id, a.set ? a.set->folder : std::string()));
}

std::string DialogRunner::talk_event(int32_t actor, std::string* trigger) const {
    const Actor* npc = s_.actor(actor);
    const Actor* p = s_.primary_actor();
    if (!npc || !p || npc == p || (npc->enemy && !npc->prefix('n'))) return std::string();
    for (const PartyMember& m : s_.party())
        if (m.handle == actor) return std::string();
    const std::string hc = code_of(*p), nc = code_of(*npc);
    if (hc.empty() || nc.empty()) return std::string();
    auto it = char_triggers_.find(actor);
    const std::string t = it != char_triggers_.end() ? it->second : room_trigger_;
    std::string ev = hc + nc;
    if (!source_for(ev, t)) return std::string();
    if (trigger) *trigger = t;
    return ev;
}

bool DialogRunner::can_talk(int32_t actor) const {
    return !hint() && !talk_event(actor).empty();
}

void DialogRunner::talk(int32_t actor) {
    if (blocks_input() || hint() || !s_.actor(actor)) return;  // sonst ersetzt ein Gespräch den Übungshinweis
    pending_talk_ = actor;
    Actor* p = s_.find(s_.party().empty() ? 0 : s_.party()[size_t(s_.primary())].handle);
    const Actor* npc = s_.actor(actor);
    if (p && dist_xz(p->position, npc->position) > kTalkDistance) {
        p->pending_exit = -1;
        if (!s_.walk_to(*p, npc->position)) p->path.clear();
    }
}

void DialogRunner::begin_talk() {
    const int32_t actor = pending_talk_;
    pending_talk_ = 0;
    Actor* npc = s_.find(actor);
    Actor* p = s_.find(s_.party().empty() ? 0 : s_.party()[size_t(s_.primary())].handle);
    if (!npc || !p) return;
    p->path.clear();
    p->path_index = 0;
    // Held wendet sich der Figur zu: belegt indirekt (burntedg dreht bei Klickdialogen nur die anderen Helden selbst,
    // nicht den sprechenden). Die Figur wendet sich dem Helden zu: vermutet.
    p->yaw = yaw_to(p->position, npc->position, p->yaw);
    npc->yaw = yaw_to(npc->position, p->position, npc->yaw);
    static const uint32_t clicked = global_index("clicked_character");
    s_.vars_.set_global(clicked, actor);
    std::string trig;
    const std::string ev = talk_event(actor, &trig);
    log_line("Takt %lld: %s spricht %s an: %s", (long long)s_.ticks(), p->id.c_str(), npc->id.c_str(),
             ev.empty() ? "kein Ereignis" : (ev + ":" + trig).c_str());
    if (!ev.empty() && start(ev, trig)) partner_ = actor;
}

void DialogRunner::next() {
    if (hint()) return;
    if (phase_ == DialogPhase::Line)
        finish_line();
    else if (phase_ == DialogPhase::Trade)
        close_trade();
}

void DialogRunner::answer_question(bool yes) {
    if (phase_ == DialogPhase::Line && line() && line()->prompt == '?') finish_line();
    if (phase_ != DialogPhase::Question) return;
    answer_ = yes ? 1 : 0;
    history_.push_back(yes ? "ja" : "nein");
    ++step_;
    enter_step();
}

void DialogRunner::choose_heroes(const std::vector<int32_t>& heroes) {
    if (phase_ != DialogPhase::ChooseHeroes) return;
    std::vector<int32_t> pick;
    for (int32_t h : heroes)
        if (std::find(candidates_.begin(), candidates_.end(), h) != candidates_.end() &&
            pick.size() + 1 < s_.party_limit())
            pick.push_back(h);
    std::vector<int32_t> rest;
    for (int32_t h : candidates_)
        if (std::find(pick.begin(), pick.end(), h) == pick.end()) rest.push_back(h);
    s_.camp().chosen(pick, rest);
    s_.set_companions(pick);
    history_.push_back("gefährten " + std::to_string(pick.size()));
    ++step_;
    enter_step();
}

void DialogRunner::close_trade() {
    if (phase_ != DialogPhase::Trade) return;
    history_.push_back("händler zu");
    ++step_;
    enter_step();
}

uint64_t DialogRunner::hash() const {
    uint64_t h = 1469598103934665603ull;
    fnv(h, int64_t(phase_));
    fnv_s(h, script_.event);
    fnv_s(h, script_.topic);
    fnv(h, int64_t(step_));
    fnv(h, break_);
    fnv(h, answer_);
    fnv(h, serial_);
    fnv(h, pending_talk_);
    fnv_s(h, room_trigger_);
    for (const auto& kv : char_triggers_) fnv(h, kv.first), fnv_s(h, kv.second);
    for (const auto& kv : topics_) fnv_s(h, kv.first), fnv(h, kv.second);
    return h;
}

}  // namespace silver::game
