#pragma once
#include <cstdint>
#include <map>
#include <vector>

#include "script/game_api.h"

namespace silver {

// GameApi ohne Spiel: protokolliert jeden Aufruf und liefert plausible Standardwerte, damit die Skripte durch
// ihre Zustände laufen (Tests, -script-trace). Die Werte sind eigene Wahl, nicht aus dem Original:
//   - Funktionen, die laut Katalog Figuren, Gegenstände, Töne, Animationen oder Effekte anlegen oder holen,
//     liefern eine neue Kennung ab kHandleBase (get_char_handle je Nummer dieselbe, get_david_char und
//     get_selected_hero immer kDavid);
//   - is_char_standing, is_char_at_pos, is_not_force_scrolling: 1 (Figuren sind sofort angekommen);
//   - is_char_handle_in_level, get_next_char_from_list, get_num_of_enemies: 0 (keine Figuren, leere Liste);
//   - get_char_handle_id: 65536 für kDavid (David hat in den Skripten die Nummer 65536), sonst 131072;
//   - randomize_int(a, b): fester Pseudozufall in [a, b), b selbst nie (Exe 0x4da200);
//   - reset_local_timer / is_local_timer_greater_than / is_local_timer_between: Zeit aus script_time;
//   - alle anderen: 0.
class NullApi : public GameApi {
public:
    static constexpr int32_t kHandleBase = 0x00a00000;
    static constexpr int32_t kDavid = kHandleBase;

    struct Call {
        uint32_t function;
        std::vector<int32_t> args;
        int32_t result;
    };

    int32_t unhandled(uint32_t function, const int32_t* args, size_t argc) override;

    // Höchstzahl gespeicherter Einzelaufrufe (Standard 0: nur zählen).
    void set_log_limit(size_t n) { log_limit_ = n; }
    const std::vector<Call>& log() const { return log_; }
    const std::map<uint32_t, uint64_t>& counts() const { return counts_; }
    void clear();

    // Zustand, der die Skripte beeinflusst (Kennungen, Zufall, Zeitgeber), für Spielstände
    // (engine/game/savegame). Zähler und Protokoll gehören nicht dazu.
    struct State {
        std::map<int32_t, int32_t> handles_by_id;
        int32_t next_handle = 1;
        uint32_t random = 0;
        int32_t timer_start = 0;
    };
    State state() const { return {handles_by_id_, next_handle_, random_, timer_start_}; }
    void set_state(const State& s) {
        handles_by_id_ = s.handles_by_id;
        next_handle_ = s.next_handle;
        random_ = s.random;
        timer_start_ = s.timer_start;
    }

private:
    int32_t result_for(uint32_t function, const int32_t* args, size_t argc);
    int32_t new_handle() { return kHandleBase + 16 * next_handle_++; }

    size_t log_limit_ = 0;
    std::vector<Call> log_;
    std::map<uint32_t, uint64_t> counts_;
    std::map<int32_t, int32_t> handles_by_id_;
    int32_t next_handle_ = 1;
    uint32_t random_ = 0x5eed1999;
    int32_t timer_start_ = 0;
};

}  // namespace silver
