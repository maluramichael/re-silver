#include "script/null_api.h"

#include <cstdlib>

#include "script/vm.h"

namespace silver {

void NullApi::clear() {
    log_.clear();
    counts_.clear();
    handles_by_id_.clear();
    next_handle_ = 1;
    random_ = 0x5eed1999;
    timer_start_ = 0;
}

int32_t NullApi::unhandled(uint32_t function, const int32_t* args, size_t argc) {
    int32_t r = result_for(function, args, argc);
    ++counts_[function];
    if (log_.size() < log_limit_) log_.push_back(Call{function, std::vector<int32_t>(args, args + argc), r});
    return r;
}

int32_t NullApi::result_for(uint32_t function, const int32_t* a, size_t n) {
    // Nummern und Bedeutung nach silver-sct docs/catalog/functions.md (vermutet, siehe engine/script/functions.cpp).
    switch (function) {
        case 37:   // is_char_standing
        case 168:  // is_char_at_pos
        case 94:   // is_not_force_scrolling
            return 1;
        case 22:   // is_char_handle_in_level
        case 126:  // get_next_char_from_list
        case 129:  // get_num_of_enemies
            return 0;
        case 112:  // get_david_char
        case 114:  // get_selected_hero
            return kDavid;
        case 102:  // get_char_handle_id
            return n >= 1 && a[0] == kDavid ? 65536 : 131072;
        case 105: {  // get_char_handle(id)
            if (n < 1) return 0;
            if (a[0] == 65536) return kDavid;
            auto it = handles_by_id_.find(a[0]);
            if (it != handles_by_id_.end()) return it->second;
            int32_t h = new_handle();
            handles_by_id_[a[0]] = h;
            return h;
        }
        case 211: {  // randomize_int(from, to): von + |Zufall| mod (bis - von), "bis" kommt nie vor (Exe 0x4da200)
            if (n < 2) return 0;
            const int64_t range = std::llabs(int64_t(a[1]) - a[0]);
            random_ = random_ * 1103515245u + 12345u;
            return range ? int32_t(a[0] + int64_t((random_ >> 8) % uint64_t(range))) : a[0];
        }
        case 213:  // reset_local_timer
            timer_start_ = vm().vars().global(GameVars::kScriptTime);
            return 0;
        case 297:  // is_local_timer_greater_than(time)
            return n >= 1 && vm().vars().global(GameVars::kScriptTime) - timer_start_ > a[0] ? 1 : 0;
        case 298: {  // is_local_timer_between(min, max)
            int32_t t = vm().vars().global(GameVars::kScriptTime) - timer_start_;
            return n >= 2 && t >= a[0] && t <= a[1] ? 1 : 0;
        }
        // Anlegen oder Holen von Objekten: neue Kennung.
        case 6:    // add_item_to_char
        case 48:   // create_item
        case 103:  // get_char_pos
        case 106:  // get_char_movement_ptr
        case 110:  // load_next_dialog
        case 146:  // fn_146 (vermutet: legt eine Figur an, "nfrink")
        case 147:  // create_char
        case 150:  // create_enemy_through_door
        case 151:  // create_enemy
        case 154:  // put_item_in_position
        case 157:  // fn_157 (vermutet: Raumanimation "lift")
        case 160:  // play_2d_anim
        case 162:  // play_loaded_sound
        case 164:  // run_enemy_generator
        case 165:  // run_wandering_generator
        case 172:  // fn_172 (Kennung aus einer Figurnummer)
        case 183:  // load_anim
        case 200:  // play_bgm
        case 236:  // fn_236 (vermutet: Ton wie play_loaded_sound)
        case 244:  // play_3d_fx
        case 246:  // apply_effect_on_char
            return new_handle();
        default:
            return 0;
    }
}

}  // namespace silver
