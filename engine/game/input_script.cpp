#include "game/input_script.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <stdexcept>

#include "core/file.h"
#include "core/log.h"
#include "game/game_session.h"
#include "game/story.h"

namespace silver::game {

namespace {

int key_code(const std::string& k) {
    static const struct {
        const char* name;
        int code;
    } kNames[] = {{"esc", ui::kKeyEscape}, {"return", ui::kKeyReturn}, {"space", ui::kKeySpace}, {"tab", ui::kKeyTab},
                  {"back", ui::kKeyBack},  {"del", ui::kKeyDelete},    {"up", ui::kKeyUp},       {"down", ui::kKeyDown},
                  {"pgup", ui::kKeyPrior}, {"pgdn", ui::kKeyNext},     {"quote", 0xde}};
    for (const auto& n : kNames)
        if (k == n.name) return n.code;
    if (k.size() >= 2 && (k[0] == 'f' || k[0] == 'F') && std::isdigit(static_cast<unsigned char>(k[1])))
        return 0x6f + std::atoi(k.c_str() + 1);  // F1 = 0x70
    if (k.size() == 1) return std::toupper(static_cast<unsigned char>(k[0]));
    throw std::runtime_error("-input: unbekannte Taste " + k);
}

}  // namespace

std::vector<InputEvent> parse_input_script(const std::string& text) {
    std::vector<InputEvent> out;
    int64_t t = 0;
    std::stringstream ss(text);
    std::string item;
    while (std::getline(ss, item, ';')) {
        item.erase(0, item.find_first_not_of(" \t\r\n"));
        if (item.empty()) continue;
        std::vector<std::string> f;
        std::stringstream is(item);
        std::string part;
        while (std::getline(is, part, ',')) f.push_back(part);
        const std::string k = f[0];
        auto word = [&](size_t i) { return i < f.size() ? f[i] : std::string(); };
        auto num = [&](size_t i) {
            if (i >= f.size()) throw std::runtime_error("-input: Wert fehlt in " + item);
            return std::atoi(f[i].c_str());
        };
        auto add = [&](InputKind kind, int64_t at) -> InputEvent& {
            InputEvent e;
            e.tick = at;
            e.kind = kind;
            out.push_back(e);
            return out.back();
        };
        auto at_mouse = [&](InputKind kind, int64_t at) {
            InputEvent& e = add(kind, at);
            e.x = num(1), e.y = num(2);
        };
        if (k == "wait") {
            t += int64_t(std::llround(std::atof(f.size() > 1 ? f[1].c_str() : "1") * kTicksPerSecond));
        } else if (k == "ticks") {
            t += num(1);
        } else if (k == "click" || k == "ctrlclick" || k == "rclick") {
            const bool right = k == "rclick";
            at_mouse(right ? InputKind::RightPress : InputKind::Press, t);
            out.back().ctrl = k == "ctrlclick";
            add(right ? InputKind::RightRelease : InputKind::Release, t + 1);
            t += 2;
        } else if (k == "dclick") {
            for (int n = 0; n < 2; ++n) {
                at_mouse(InputKind::Press, t + 2 * n);
                add(InputKind::Release, t + 2 * n + 1);
            }
            t += 4;
        } else if (k == "move" || k == "drag") {
            at_mouse(InputKind::Move, t++);
        } else if (k == "down") {
            at_mouse(InputKind::Press, t++);
        } else if (k == "rdown") {
            at_mouse(InputKind::RightPress, t++);
        } else if (k == "up") {
            add(InputKind::Release, t++);
        } else if (k == "rup") {
            add(InputKind::RightRelease, t++);
        } else if (k == "key") {
            add(InputKind::Key, t++).key = key_code(word(1));
        } else if (k == "type") {
            add(InputKind::Type, t++).text = item.size() > 5 ? item.substr(5) : std::string();
        } else if (k == "hold" || k == "release") {
            add(k == "hold" ? InputKind::Hold : InputKind::HoldRelease, t).key = key_code(word(1));
        } else if (k == "ctrl" || k == "shift") {
            add(k == "ctrl" ? InputKind::Ctrl : InputKind::Shift, t).key = f.size() > 1 ? num(1) : 1;
        } else if (k == "goto") {
            InputEvent& e = add(InputKind::Goto, t++);
            e.text = word(1), e.x = f.size() > 2 ? num(2) : 0;
        } else if (k == "var") {
            InputEvent& e = add(InputKind::Var, t++);
            e.x = num(1), e.y = num(2);
        } else if (k == "map") {
            add(InputKind::Map, t++);
        } else if (k == "orb") {
            InputEvent& e = add(InputKind::Orb, t++);
            e.x = num(1), e.y = f.size() > 2 ? num(2) : -1;
        } else if (k == "exit") {
            InputEvent& e = add(InputKind::Exit, t++);
            e.text = word(1);
            e.x = !e.text.empty() && std::isdigit(static_cast<unsigned char>(e.text[0])) ? num(1) : -1;
        } else if (k == "walk") {
            InputEvent& e = add(InputKind::Walk, t++);
            if (std::sscanf(item.c_str(), "walk,%f,%f,%f", &e.point.x, &e.point.y, &e.point.z) != 3)
                throw std::runtime_error("-input: walk,x,y,z erwartet: " + item);
        } else if (k == "clickzone") {
            add(InputKind::ClickZone, t++).x = num(1);
        } else if (k == "shot") {
            add(InputKind::Shot, t++).text = f.size() > 1 ? f[1] : "shot.bmp";
        } else if (k == "snapshot") {
            add(InputKind::Snapshot, t++).text = f.size() > 1 ? f[1] : "snapshot.sav";
        } else if (k == "die") {
            add(InputKind::Die, t++);
        } else if (k == "end") {
            add(InputKind::End, t++);
        } else if (k == "chronicler") {
            add(InputKind::Chronicler, t++);
        } else if (k == "quit") {
            add(InputKind::Quit, t++);
        } else {
            throw std::runtime_error("-input: unbekannter Befehl " + k);
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const InputEvent& a, const InputEvent& b) { return a.tick < b.tick; });
    return out;
}

std::string read_input_script(const std::string& argument) {
    if (argument.empty() || argument[0] != '@') return argument;
    const std::vector<uint8_t> bytes = read_file(argument.substr(1));
    std::stringstream ss(std::string(bytes.begin(), bytes.end()));
    std::string line, out;
    while (std::getline(ss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos || line[first] == '#') continue;
        out += line + ';';
    }
    return out;
}

void InputPlayer::step(int64_t tick, InputFrame& in, std::string& typed, std::vector<InputEvent>& rest) {
    const bool was_left = left_, was_right = right_;
    bool ctrl_once = false;
    while (next_ < events_.size() && events_[next_].tick <= tick) {
        const InputEvent& e = events_[next_++];
        switch (e.kind) {
            case InputKind::Press:
                mouse_x_ = e.x, mouse_y_ = e.y, left_ = true;
                ctrl_once = ctrl_once || e.ctrl;
                break;
            case InputKind::Release:
                left_ = false;
                break;
            case InputKind::RightPress:
                mouse_x_ = e.x, mouse_y_ = e.y, right_ = true;
                break;
            case InputKind::RightRelease:
                right_ = false;
                break;
            case InputKind::Move:
                mouse_x_ = e.x, mouse_y_ = e.y;
                break;
            case InputKind::Key:
                in.ui.key_pressed[e.key & 0xff] = true;
                // Buchstaben, Ziffern und Leertaste gelten auch als getippt (Namen der Spielstände).
                if ((e.key >= 'A' && e.key <= 'Z') || (e.key >= '0' && e.key <= '9') || e.key == ui::kKeySpace)
                    typed += e.key >= 'A' && e.key <= 'Z' ? char(e.key - 'A' + 'a') : char(e.key);
                break;
            case InputKind::Hold:
                keys_[e.key & 0xff] = true, in.ui.key_pressed[e.key & 0xff] = true;
                break;
            case InputKind::HoldRelease:
                keys_[e.key & 0xff] = false;
                break;
            case InputKind::Ctrl:
                ctrl_ = e.key != 0;
                break;
            case InputKind::Shift:
                shift_ = e.key != 0;
                break;
            case InputKind::Type:
                typed += e.text;
                break;
            default:
                rest.push_back(e);
                break;
        }
    }
    in.ui.mouse_x = mouse_x_, in.ui.mouse_y = mouse_y_;
    in.ui.left_down = left_, in.ui.right_down = right_;
    in.ui.left_pressed = left_ && !was_left, in.ui.left_released = !left_ && was_left;
    in.ui.right_pressed = right_ && !was_right, in.ui.right_released = !right_ && was_right;
    in.ctrl = ctrl_ || ctrl_once, in.shift = shift_;
    for (int k = 0; k < 256; ++k) in.key_down[k] = keys_[k];
}

bool apply_input_event(GameSession& s, const InputEvent& e, InputFrame& in) {
    switch (e.kind) {
        case InputKind::Goto:
            s.debug_goto(e.text, e.x);
            return true;
        case InputKind::Var:
            s.debug_set_script_var(uint32_t(e.x), e.y);
            return true;
        case InputKind::Map:
            s.story().give_map();
            return true;
        case InputKind::Orb:
            s.submit(Command::select_orb(e.x, e.y));
            return true;
        case InputKind::Walk:
            s.submit(Command::move_to(e.point, true));
            return true;
        case InputKind::Exit: {
            // Wie ein Klick auf das Ausgangssymbol: Nummer oder erster Ausgang mit diesem Ziel.
            int n = e.x;
            if (s.has_room())
                for (const RoomExit& x : s.room().exits)
                    if (n < 0 && !e.text.empty() && x.target.compare(0, e.text.size(), e.text) == 0) n = x.exit;
            if (n >= 0) s.submit(Command::use_exit(n, true));
            return true;
        }
        case InputKind::ClickZone: {
            // Linksklick auf die Bildmitte der Klickfläche dieser Art (game/room.h RoomZone).
            if (!s.has_room()) return true;
            for (const RoomZone& z : s.room().zones) {
                float x = 0, y = 0, d = 0;
                if (z.type != e.x || !s.room().projection.project(z.center, x, y, d)) continue;
                in.ui.mouse_x = int(x) - s.scroll_x(), in.ui.mouse_y = int(y) - s.scroll_y();
                in.ui.left_pressed = in.ui.left_down = true;
                log_line("Takt %lld: Klick auf Klickfläche %d bei %d,%d", (long long)s.ticks(), z.type, in.ui.mouse_x,
                         in.ui.mouse_y);
                break;
            }
            return true;
        }
        default:
            return false;
    }
}

}  // namespace silver::game
