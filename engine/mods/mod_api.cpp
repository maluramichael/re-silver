#include "mods/mod_api.h"

#include <algorithm>
#include <climits>
#include <stdexcept>

#include "re/lua_host.h"

namespace silver::mods {
namespace {

using re::LuaValue;
using Args = std::vector<LuaValue>;

[[noreturn]] void bad_argument(const char* fn, size_t index, const char* want) {
    throw std::runtime_error(std::string(fn) + ": argument " + std::to_string(index + 1) + " must be " + want);
}

int int_arg(const Args& args, size_t index, const char* fn) {
    if (index >= args.size()) bad_argument(fn, index, "a number");
    const LuaValue& v = args[index];
    int64_t n = 0;
    if (v.type == LuaValue::Type::Integer)
        n = v.integer;
    else if (v.type == LuaValue::Type::Number)
        n = static_cast<int64_t>(v.number);
    else
        bad_argument(fn, index, "a number");
    return static_cast<int>(std::max<int64_t>(INT_MIN, std::min<int64_t>(INT_MAX, n)));
}

std::string text_arg(const Args& args, size_t index, const char* fn) {
    if (index >= args.size() || args[index].type != LuaValue::Type::String) bad_argument(fn, index, "a string");
    return args[index].text;
}

LuaValue text_or_nil(const std::string& s) {
    return s.empty() ? LuaValue() : LuaValue::make_text(s);
}

// Variablen, die die Engine selbst führt (Gebiet, Raum, Bezugsobjekt, gesteuerte Figur, Raumzeit, Spielstandzähler,
// Inhalt der nächsten Figur, angeklickte Tür und Figur): Mods lesen sie, schreiben sie nicht (game/script).
bool engine_variable(int n) {
    return n == 0 || n == 1 || n == 18 || n == 31 || n == 32 || n == 37 || n == 68 || n == 81 || n == 91;
}

LuaValue game_tick(ApiContext& c, const Args&) {
    return LuaValue::make_int(c.state->tick());
}
LuaValue game_room(ApiContext& c, const Args&) {
    return text_or_nil(c.state->room());
}
LuaValue game_var(ApiContext& c, const Args& a) {
    return LuaValue::make_int(c.state->var(int_arg(a, 0, "game.var")));
}
LuaValue game_set_var(ApiContext& c, const Args& a) {
    const int n = int_arg(a, 0, "game.set_var");
    const int value = int_arg(a, 1, "game.set_var");
    return LuaValue::make_bool(!engine_variable(n) && c.state->set_var(n, value));
}
LuaValue game_gold(ApiContext& c, const Args&) {
    return LuaValue::make_int(c.state->gold());
}
LuaValue game_add_gold(ApiContext& c, const Args& a) {
    return LuaValue::make_int(c.state->add_gold(int_arg(a, 0, "game.add_gold")));
}
LuaValue hero_count(ApiContext& c, const Args&) {
    return LuaValue::make_int(c.state->party_size());
}
LuaValue hero_id(ApiContext& c, const Args& a) {
    return text_or_nil(c.state->hero_id(int_arg(a, 0, "hero.id")));
}
LuaValue hero_hp(ApiContext& c, const Args& a) {
    const int index = int_arg(a, 0, "hero.hp");
    return index < 1 || index > c.state->party_size() ? LuaValue() : LuaValue::make_int(c.state->hero_hp(index));
}
LuaValue hero_max_hp(ApiContext& c, const Args& a) {
    const int index = int_arg(a, 0, "hero.max_hp");
    return index < 1 || index > c.state->party_size() ? LuaValue() : LuaValue::make_int(c.state->hero_max_hp(index));
}
LuaValue hero_heal(ApiContext& c, const Args& a) {
    const int index = int_arg(a, 0, "hero.heal");
    return LuaValue::make_int(c.state->heal_hero(index, std::max(0, int_arg(a, 1, "hero.heal"))));
}
LuaValue hero_hurt(ApiContext& c, const Args& a) {
    const int index = int_arg(a, 0, "hero.hurt");
    return LuaValue::make_int(c.state->hurt_hero(index, std::max(0, int_arg(a, 1, "hero.hurt"))));
}
LuaValue ui_text(ApiContext& c, const Args& a) {
    const int x = int_arg(a, 0, "ui.text");
    const int y = int_arg(a, 1, "ui.text");
    std::string text = utf8_to_font_text(text_arg(a, 2, "ui.text"));
    if (text.size() > kMaxTextBytes) text.resize(kMaxTextBytes);
    if (c.texts->size() < kMaxTexts) c.texts->push_back({x, y, std::move(text)});
    return LuaValue();
}

}  // namespace

const std::vector<ApiFunction>& api_functions() {
    static const std::vector<ApiFunction> functions = {
        {"game", "tick", game_tick},       {"game", "room", game_room}, {"game", "var", game_var},
        {"game", "set_var", game_set_var}, {"game", "gold", game_gold}, {"game", "add_gold", game_add_gold},
        {"hero", "count", hero_count},     {"hero", "id", hero_id},     {"hero", "hp", hero_hp},
        {"hero", "max_hp", hero_max_hp},   {"hero", "heal", hero_heal}, {"hero", "hurt", hero_hurt},
        {"ui", "text", ui_text},
    };
    return functions;
}

void register_api(re::LuaHost& host, ApiContext& ctx) {
    ApiContext* context = &ctx;
    for (const ApiFunction& f : api_functions()) {
        auto call = f.call;
        host.add_function(f.table, f.name, [context, call](const Args& args) { return call(*context, args); });
    }
}

std::string utf8_to_font_text(const std::string& utf8) {
    std::string out;
    for (size_t i = 0; i < utf8.size();) {
        const unsigned char c = static_cast<unsigned char>(utf8[i]);
        if (c < 0x80) {
            out += static_cast<char>(c);
            ++i;
        } else if ((c & 0xe0) == 0xc0 && i + 1 < utf8.size() && (utf8[i + 1] & 0xc0) == 0x80) {
            const unsigned code = (unsigned(c & 0x1f) << 6) | unsigned(utf8[i + 1] & 0x3f);
            out += code < 0x100 ? static_cast<char>(code) : '?';
            i += 2;
        } else {
            out += '?';
            ++i;
            while (i < utf8.size() && (static_cast<unsigned char>(utf8[i]) & 0xc0) == 0x80) ++i;  // Rest der Folge
        }
    }
    return out;
}

}  // namespace silver::mods
