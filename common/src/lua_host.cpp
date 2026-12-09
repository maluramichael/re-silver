// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
#include "re/lua_host.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <exception>
#include <map>
#include <utility>

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

// Regel für alle Funktionen, die Lua aufruft (lua_CFunction): Lua meldet Fehler per longjmp, das überspringt
// Destruktoren. Darum steht dort keine Variable mit Destruktor (std::string, std::vector) über einem Aufruf, der
// einen Fehler auslösen kann (luaL_check*, lua_push*, lua_call, luaL_error). Das C++ steckt in Hilfsfunktionen
// ohne Lua-Aufruf, die keine Ausnahme nach außen lassen.

namespace re {

LuaValue LuaValue::make_bool(bool v) {
    LuaValue r;
    r.type = Type::Boolean;
    r.boolean = v;
    return r;
}

LuaValue LuaValue::make_int(int64_t v) {
    LuaValue r;
    r.type = Type::Integer;
    r.integer = v;
    return r;
}

LuaValue LuaValue::make_number(double v) {
    LuaValue r;
    r.type = Type::Number;
    r.number = v;
    return r;
}

LuaValue LuaValue::make_text(std::string v) {
    LuaValue r;
    r.type = Type::String;
    r.text = std::move(v);
    return r;
}

namespace {

constexpr int kTick = 256;  // Befehle zwischen zwei Aufrufen des Zählers
constexpr size_t kMaxNameLength = 64;
constexpr int kMaxLogLines = 100;
constexpr size_t kMaxLogLine = 1024;
char g_handlers_key;        // Adresse als Schlüssel in der Registry: Ereignisname -> Liste der Handler
size_t g_total_in_use = 0;  // Bytes aller Maschinen (nur für Tests, siehe LuaHost::total_memory_in_use)

struct HostState;
HostState* state_of(lua_State* L);

struct HostState {
    LuaHostOptions opt;
    lua_State* L = nullptr;

    // Allokator
    size_t used = 0, peak = 0, limit = 0;
    bool deny_pending = false;  // eine Anforderung wurde abgelehnt und Lua hat sie noch nicht erfolgreich wiederholt
    void* deny_ptr = nullptr;
    size_t deny_osize = 0, deny_nsize = 0;
    bool mem_hit = false;

    // Befehlszähler
    uint64_t spent = 0, last_spent = 0;
    bool instr_hit = false;

    // Zustand
    bool in_call = false;
    bool faulted = false;
    LuaReport fault;
    int log_budget = 0;
    unsigned callback_errors = 0;  // Ausnahmen aus Rückrufen des Spiels, vom Host abgefangen
    uint32_t rng_state = 1;
    std::map<std::string, size_t> handlers;
    std::deque<LuaNative> natives;

    // Übergabe an Funktionen, die Lua ruft (statt lokaler Variablen mit Destruktor, siehe oben).
    std::vector<LuaValue> native_args;
    LuaValue native_result;
    std::string native_error;

    uint32_t next_random() noexcept {
        try {
            if (opt.random) return opt.random();
        } catch (...) {
            ++callback_errors;  // der Zufall des Spiels darf nicht werfen; dann gilt die eigene Folge
        }
        uint32_t x = rng_state ? rng_state : 1;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        rng_state = x;
        return x;
    }

    bool event_known(const char* name, size_t len) const noexcept {
        if (opt.known_events.empty()) return true;
        for (const std::string& e : opt.known_events)
            if (e.size() == len && std::memcmp(e.data(), name, len) == 0) return true;
        return false;
    }

    // 0 angemeldet, 1 zu viele Handler, 2 kein Speicher.
    int count_handler(const char* name, size_t len) noexcept {
        try {
            size_t& n = handlers[std::string(name, len)];
            if (opt.max_handlers_per_event && n >= opt.max_handlers_per_event) return 1;
            ++n;
            return 0;
        } catch (...) {
            return 2;
        }
    }

    void write_log(const char* s, size_t len) noexcept {
        if (!opt.log || log_budget <= 0) return;
        --log_budget;
        try {
            opt.log(std::string(s, std::min(len, kMaxLogLine)));
        } catch (...) {
            ++callback_errors;  // ein werfender Empfänger darf Lua nicht durchbrechen
        }
    }

    void begin_call();
    bool call(const std::string& where, lua_CFunction fn, void* ctx);
    void stop(LuaFault kind, const std::string& where, const std::string& message);
};

HostState* state_of(lua_State* L) {
    void* ud = nullptr;
    lua_getallocf(L, &ud);
    return static_cast<HostState*>(ud);
}

// ---------- Allokator mit Grenze ----------

void* limited_alloc(void* ud, void* ptr, size_t osize, size_t nsize) {
    HostState* h = static_cast<HostState*>(ud);
    if (nsize == 0) {  // freigeben (gelingt immer)
        if (ptr) {
            h->used -= osize;
            g_total_in_use -= osize;
            std::free(ptr);
        }
        return nullptr;
    }
    const size_t old = ptr ? osize : 0;  // bei ptr == nullptr steht in osize die Art des Objekts
    if (nsize > old && h->limit) {
        const size_t grow = nsize - old;
        if (h->used > h->limit || grow > h->limit - h->used) {
            // Lua räumt nach einer Ablehnung auf und wiederholt dieselbe Anforderung: erst die zweite Ablehnung
            // derselben Anforderung zählt als Überschreitung.
            if (h->deny_pending && h->deny_ptr == ptr && h->deny_osize == osize && h->deny_nsize == nsize) {
                h->mem_hit = true;
            } else {
                h->deny_pending = true;
                h->deny_ptr = ptr;
                h->deny_osize = osize;
                h->deny_nsize = nsize;
            }
            return nullptr;
        }
    }
    void* p = std::realloc(ptr, nsize);
    if (!p) return nsize <= old ? ptr : nullptr;  // Verkleinern darf nie scheitern
    h->used = h->used - old + nsize;
    g_total_in_use = g_total_in_use - old + nsize;
    h->peak = std::max(h->peak, h->used);
    if (h->deny_pending && h->deny_osize == osize && h->deny_nsize == nsize) h->deny_pending = false;
    return p;
}

// ---------- Befehlszähler ----------

void count_hook(lua_State* L, lua_Debug*) {
    HostState* h = state_of(L);
    h->spent += h->instr_hit ? 1 : kTick;
    if (h->instr_hit || (h->opt.max_instructions && h->spent > h->opt.max_instructions)) {
        // Ab jetzt zählt jeder Befehl: ein pcall in der Schleife fängt den Fehler nur bis zum nächsten Befehl.
        h->instr_hit = true;
        lua_sethook(L, count_hook, LUA_MASKCOUNT, 1);
        luaL_error(L, "instruction limit exceeded");
    }
}

int panic_handler(lua_State* L) {
    const char* m = lua_tostring(L, -1);
    std::fprintf(stderr, "Lua-Host: Fehler außerhalb eines geschützten Aufrufs: %s\n", m ? m : "?");
    std::abort();
}

int message_handler(lua_State* L) {
    const char* msg = lua_tostring(L, 1);
    if (!msg) {
        if (luaL_callmeta(L, 1, "__tostring") && lua_type(L, -1) == LUA_TSTRING) return 1;
        msg = lua_pushfstring(L, "(error object is a %s value)", luaL_typename(L, 1));
    }
    luaL_traceback(L, L, msg, 1);
    return 1;
}

// ---------- Werte ----------

void push_value(lua_State* L, const LuaValue& v) {
    switch (v.type) {
        case LuaValue::Type::Nil:
            lua_pushnil(L);
            break;
        case LuaValue::Type::Boolean:
            lua_pushboolean(L, v.boolean ? 1 : 0);
            break;
        case LuaValue::Type::Integer:
            lua_pushinteger(L, static_cast<lua_Integer>(v.integer));
            break;
        case LuaValue::Type::Number:
            lua_pushnumber(L, static_cast<lua_Number>(v.number));
            break;
        case LuaValue::Type::String:
            lua_pushlstring(L, v.text.data(), v.text.size());
            break;
    }
}

// Liest den Wert bei idx ohne Umwandlung (keine Lua-Fehler möglich). false für Tabellen, Funktionen usw.
bool read_value(lua_State* L, int idx, LuaValue* out) noexcept {
    try {
        switch (lua_type(L, idx)) {
            case LUA_TNIL:
                *out = LuaValue();
                return true;
            case LUA_TBOOLEAN:
                *out = LuaValue::make_bool(lua_toboolean(L, idx) != 0);
                return true;
            case LUA_TNUMBER:
                *out = lua_isinteger(L, idx) ? LuaValue::make_int(lua_tointeger(L, idx))
                                             : LuaValue::make_number(lua_tonumber(L, idx));
                return true;
            case LUA_TSTRING: {
                size_t len = 0;
                const char* s = lua_tolstring(L, idx, &len);
                *out = LuaValue::make_text(std::string(s, len));
                return true;
            }
            default:
                return false;
        }
    } catch (...) {
        return false;
    }
}

// ---------- Funktionen für Mods ----------

int l_log(lua_State* L) {
    HostState* h = state_of(L);
    const int n = lua_gettop(L);
    luaL_Buffer b;
    luaL_buffinit(L, &b);
    for (int i = 1; i <= n; ++i) {
        if (i > 1) luaL_addchar(&b, '\t');  // vor luaL_tolstring: luaL_addvalue erwartet den Wert ganz oben
        luaL_tolstring(L, i, nullptr);
        luaL_addvalue(&b);
    }
    luaL_pushresult(&b);
    size_t len = 0;
    const char* s = lua_tolstring(L, -1, &len);
    h->write_log(s, len);
    return 0;
}

int l_register_handler(lua_State* L) {
    HostState* h = state_of(L);
    size_t len = 0;
    const char* name = luaL_checklstring(L, 1, &len);
    luaL_checktype(L, 2, LUA_TFUNCTION);
    if (len == 0 || len > kMaxNameLength) return luaL_error(L, "register_handler: invalid event name");
    if (!h->event_known(name, len)) return luaL_error(L, "register_handler: unknown event '%s'", name);
    const int counted = h->count_handler(name, len);
    if (counted == 1) return luaL_error(L, "register_handler: too many handlers for '%s'", name);
    if (counted == 2) return luaL_error(L, "not enough memory");
    lua_rawgetp(L, LUA_REGISTRYINDEX, &g_handlers_key);  // 3: Ereignisname -> Liste
    lua_pushvalue(L, 1);
    lua_rawget(L, 3);  // 4: Liste
    if (lua_isnil(L, 4)) {
        lua_pop(L, 1);
        lua_createtable(L, 4, 0);
        lua_pushvalue(L, 1);
        lua_pushvalue(L, 4);
        lua_rawset(L, 3);
    }
    lua_pushvalue(L, 2);
    lua_rawseti(L, 4, static_cast<lua_Integer>(lua_rawlen(L, 4)) + 1);
    return 0;
}

int l_random(lua_State* L) {
    HostState* h = state_of(L);
    const int n = lua_gettop(L);
    lua_Integer low = 1, up = 0;
    if (n == 0) {
        lua_pushnumber(L, static_cast<lua_Number>(h->next_random()) / 4294967296.0);
        return 1;
    }
    if (n == 1) {
        up = luaL_checkinteger(L, 1);
        if (up == 0) {  // wie math.random(0): eine ganze Zufallszahl
            lua_pushinteger(L, static_cast<lua_Integer>(h->next_random()));
            return 1;
        }
    } else if (n == 2) {
        low = luaL_checkinteger(L, 1);
        up = luaL_checkinteger(L, 2);
    } else {
        return luaL_error(L, "wrong number of arguments");
    }
    luaL_argcheck(L, low <= up, n, "interval is empty");
    const uint64_t range = static_cast<uint64_t>(up) - static_cast<uint64_t>(low);
    uint64_t r = h->next_random();
    if (range >= 0xFFFFFFFFull) r = (r << 32) | h->next_random();
    const uint64_t v = range == UINT64_MAX ? r : r % (range + 1);
    lua_pushinteger(L, static_cast<lua_Integer>(static_cast<uint64_t>(low) + v));
    return 1;
}

// Ruft die Rückgabe der Funktion des Spiels: Argumente und Ergebnis liegen im Zustand, nicht auf dem Stapel von C++.
// 0 gut, -1 Fehlertext in native_error, sonst die Nummer des Arguments, dessen Art nicht unterstützt wird.
int run_native(HostState* h, LuaNative* fn, lua_State* L, int nargs) noexcept {
    h->native_args.clear();
    try {
        for (int i = 1; i <= nargs; ++i) {
            LuaValue v;
            if (!read_value(L, i, &v)) return i;
            h->native_args.push_back(std::move(v));
        }
        h->native_result = (*fn)(h->native_args);
        return 0;
    } catch (const std::exception& e) {
        try {
            h->native_error = e.what();
        } catch (...) {
            ++h->callback_errors;  // kein Speicher für den Text: der Fehler bleibt ohne Text
        }
        return -1;
    } catch (...) {
        h->native_error = "unknown error";
        return -1;
    }
}

int l_native(lua_State* L) {
    HostState* h = state_of(L);
    LuaNative* fn = static_cast<LuaNative*>(lua_touserdata(L, lua_upvalueindex(1)));
    const int status = run_native(h, fn, L, lua_gettop(L));
    if (status > 0) return luaL_argerror(L, status, "unsupported type");
    if (status < 0) return luaL_error(L, "%s", h->native_error.c_str());
    push_value(L, h->native_result);
    return 1;
}

// load nur im Textmodus: der Aufrufer darf den Modus nicht wählen (kein Bytecode, der die Prüfungen von Lua umgeht).
int sandbox_load(lua_State* L) {
    const int top = lua_gettop(L);
    lua_pushvalue(L, lua_upvalueindex(1));  // das ursprüngliche load
    lua_pushvalue(L, 1);
    if (top >= 2)
        lua_pushvalue(L, 2);
    else
        lua_pushnil(L);
    lua_pushliteral(L, "t");
    if (top >= 4) lua_pushvalue(L, 4);
    lua_call(L, top >= 4 ? 4 : 3, LUA_MULTRET);
    return lua_gettop(L) - top;
}

// setmetatable ohne __gc: Lua ruft Finalizer mit abgeschaltetem Haken auf (lgc.c, GCTM setzt allowhook = 0), der
// Befehlszähler griffe dort nicht, und lua_close (beim Ende der Sitzung) führt alle offenen Finalizer aus. Ein Mod mit
// `__gc = function() while true do end end` hielte das Spiel an. Lua merkt einen Wert nur im Augenblick von
// setmetatable für die Finalisierung vor; ohne __gc in diesem Augenblick bleibt ein später ergänztes __gc wirkungslos.
int sandbox_setmetatable(lua_State* L) {
    const int top = lua_gettop(L);
    if (lua_istable(L, 2)) {
        lua_pushliteral(L, "__gc");
        lua_rawget(L, 2);
        if (!lua_isnil(L, -1)) return luaL_error(L, "__gc metamethods are not allowed");
        lua_pop(L, 1);
    }
    lua_pushvalue(L, lua_upvalueindex(1));  // das ursprüngliche setmetatable
    for (int i = 1; i <= top; ++i) lua_pushvalue(L, i);
    lua_call(L, top, LUA_MULTRET);
    return lua_gettop(L) - top;
}

// ---------- Aufbau und Aufrufe (laufen unter lua_pcall) ----------

void clear_field(lua_State* L, const char* table, const char* field) {
    lua_getglobal(L, table);
    lua_pushnil(L);
    lua_setfield(L, -2, field);
    lua_pop(L, 1);
}

int setup_cfn(lua_State* L) {
    luaL_requiref(L, "_G", luaopen_base, 1);
    lua_pop(L, 1);
    luaL_requiref(L, LUA_COLIBNAME, luaopen_coroutine, 1);
    lua_pop(L, 1);
    luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1);
    lua_pop(L, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
    lua_pop(L, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
    lua_pop(L, 1);
    luaL_requiref(L, LUA_UTF8LIBNAME, luaopen_utf8, 1);
    lua_pop(L, 1);

    // Was Dateien lädt, den Zufall oder die Uhr der Lua-Bibliothek nutzt, fällt weg.
    for (const char* name : {"dofile", "loadfile", "warn"}) {
        lua_pushnil(L);
        lua_setglobal(L, name);
    }
    clear_field(L, "string", "dump");
    clear_field(L, "math", "random");
    clear_field(L, "math", "randomseed");
    lua_getglobal(L, "load");
    lua_pushcclosure(L, sandbox_load, 1);
    lua_setglobal(L, "load");
    lua_getglobal(L, "setmetatable");
    lua_pushcclosure(L, sandbox_setmetatable, 1);
    lua_setglobal(L, "setmetatable");
    lua_pushcfunction(L, l_log);
    lua_setglobal(L, "print");

    lua_newtable(L);
    lua_rawsetp(L, LUA_REGISTRYINDEX, &g_handlers_key);

    lua_newtable(L);
    lua_pushcfunction(L, l_register_handler);
    lua_setfield(L, -2, "register_handler");
    lua_pushcfunction(L, l_random);
    lua_setfield(L, -2, "random");
    lua_pushcfunction(L, l_log);
    lua_setfield(L, -2, "log");
    lua_pushstring(L, state_of(L)->opt.api_version.c_str());
    lua_setfield(L, -2, "api");
    lua_setglobal(L, "engine");
    return 0;
}

struct NativeCtx {
    const std::string* table;
    const std::string* name;
    LuaNative* fn;
};

int add_native_cfn(lua_State* L) {
    const NativeCtx* c = static_cast<const NativeCtx*>(lua_touserdata(L, 1));
    const bool in_table = !c->table->empty();
    if (in_table) {
        lua_getglobal(L, c->table->c_str());
        if (!lua_istable(L, -1)) {
            lua_pop(L, 1);
            lua_newtable(L);
            lua_pushvalue(L, -1);
            lua_setglobal(L, c->table->c_str());
        }
    }
    lua_pushlightuserdata(L, c->fn);
    lua_pushcclosure(L, l_native, 1);
    if (in_table)
        lua_setfield(L, -2, c->name->c_str());
    else
        lua_setglobal(L, c->name->c_str());
    return 0;
}

struct LoadCtx {
    const std::string* chunk_name;
    const std::string* source;
};

int load_cfn(lua_State* L) {
    const LoadCtx* c = static_cast<const LoadCtx*>(lua_touserdata(L, 1));
    if (luaL_loadbufferx(L, c->source->data(), c->source->size(), c->chunk_name->c_str(), "t") != LUA_OK)
        return lua_error(L);
    lua_call(L, 0, 0);
    return 0;
}

struct EmitCtx {
    const std::string* event;
    const std::vector<LuaValue>* args;
    size_t called;
    LuaValue result;
};

int emit_cfn(lua_State* L) {
    EmitCtx* c = static_cast<EmitCtx*>(lua_touserdata(L, 1));
    lua_rawgetp(L, LUA_REGISTRYINDEX, &g_handlers_key);
    lua_pushlstring(L, c->event->data(), c->event->size());
    lua_rawget(L, -2);
    if (!lua_istable(L, -1)) return 0;
    const int list = lua_gettop(L);
    const lua_Integer n =
        static_cast<lua_Integer>(lua_rawlen(L, list));  // Anmeldungen während des Aufrufs zählen nicht
    const int nargs = static_cast<int>(c->args->size());
    for (lua_Integer i = 1; i <= n; ++i) {
        luaL_checkstack(L, nargs + 3, "too many arguments");
        lua_rawgeti(L, list, i);
        for (const LuaValue& a : *c->args) push_value(L, a);
        lua_call(L, nargs, 1);
        ++c->called;
        if (!read_value(L, -1, &c->result)) c->result = LuaValue();
        lua_pop(L, 1);
    }
    return 0;
}

void HostState::begin_call() {
    spent = 0;
    instr_hit = false;
    mem_hit = false;
    deny_pending = false;
    log_budget = kMaxLogLines;
    if (opt.max_instructions)
        lua_sethook(L, count_hook, LUA_MASKCOUNT, kTick);
    else
        lua_sethook(L, nullptr, 0, 0);
}

void HostState::stop(LuaFault kind, const std::string& where, const std::string& message) {
    faulted = true;
    fault.kind = kind;
    fault.where = where;
    fault.message = message;
    if (opt.report) {
        try {
            opt.report(fault);
        } catch (...) {
            ++callback_errors;  // der Empfänger der Meldung wirft: der Mod ist trotzdem gestoppt
        }
    }
}

bool HostState::call(const std::string& where, lua_CFunction fn, void* ctx) {
    if (faulted || !L) return false;
    begin_call();
    in_call = true;
    lua_settop(L, 0);
    lua_pushcfunction(L, message_handler);
    lua_pushcfunction(L, fn);
    lua_pushlightuserdata(L, ctx);
    const int status = lua_pcall(L, 1, 0, 1);
    in_call = false;
    std::string message;
    if (status != LUA_OK) {
        const char* m = lua_tostring(L, -1);
        message = m ? m : "(unknown error)";
    }
    lua_settop(L, 0);
    last_spent = spent;
    LuaFault kind = status == LUA_OK ? LuaFault::None : LuaFault::Error;
    if (status == LUA_ERRMEM || mem_hit || deny_pending) {
        kind = LuaFault::MemoryLimit;
        if (message.empty() || status == LUA_OK)
            message = "memory limit of " + std::to_string(limit) + " bytes exceeded";
    } else if (instr_hit) {
        kind = LuaFault::InstructionLimit;
        if (status == LUA_OK) message = "instruction limit exceeded (the mod caught the error)";
    }
    deny_pending = false;
    if (kind == LuaFault::None) return true;
    stop(kind, where, message);
    return false;
}

bool simple_name(const std::string& s) {
    if (s.empty() || s.size() > kMaxNameLength) return false;
    for (const char c : s)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return false;
    return !(s[0] >= '0' && s[0] <= '9');
}

}  // namespace

struct LuaHost::Impl : HostState {};

LuaHost::LuaHost(LuaHostOptions options) : impl_(std::make_unique<Impl>()) {
    HostState& h = *impl_;
    h.opt = std::move(options);
    h.limit = h.opt.max_memory;
    h.rng_state = h.opt.random_seed;
    h.L = lua_newstate(limited_alloc, static_cast<HostState*>(impl_.get()));
    if (!h.L) {
        h.stop(LuaFault::MemoryLimit, "create", "could not create the Lua state (memory limit too small?)");
        return;
    }
    lua_atpanic(h.L, panic_handler);
    if (!h.call("setup", setup_cfn, nullptr) && h.L) {
        lua_close(h.L);
        h.L = nullptr;
        h.used = 0;
    }
}

LuaHost::~LuaHost() {
    if (impl_ && impl_->L) lua_close(impl_->L);
}

bool LuaHost::add_function(const std::string& table, const std::string& name, LuaNative fn) {
    HostState& h = *impl_;
    if ((!table.empty() && !simple_name(table)) || !simple_name(name) || !fn) return false;
    h.natives.push_back(std::move(fn));
    NativeCtx ctx{&table, &name, &h.natives.back()};
    return h.call("add_function " + name, add_native_cfn, &ctx);
}

bool LuaHost::load_script(const std::string& chunk_name, const std::string& source) {
    HostState& h = *impl_;
    if (h.faulted || !h.L || h.in_call) return false;
    if (source.size() > h.opt.max_script_bytes) {
        h.stop(LuaFault::Error, "load", "script too large: " + std::to_string(source.size()) + " bytes");
        return false;
    }
    const std::string name = "@" + chunk_name;
    LoadCtx ctx{&name, &source};
    return h.call("load", load_cfn, &ctx);
}

LuaEmitResult LuaHost::emit(const std::string& event, const std::vector<LuaValue>& args) {
    LuaEmitResult r;
    HostState& h = *impl_;
    if (h.faulted || !h.L || h.in_call) return r;
    EmitCtx ctx{&event, &args, 0, LuaValue()};
    r.ok = h.call("emit " + event, emit_cfn, &ctx);
    r.called = ctx.called;
    r.last_result = std::move(ctx.result);
    return r;
}

size_t LuaHost::handler_count(const std::string& event) const {
    const auto it = impl_->handlers.find(event);
    return it == impl_->handlers.end() ? 0 : it->second;
}

bool LuaHost::usable() const {
    return impl_->L && !impl_->faulted;
}

bool LuaHost::faulted() const {
    return impl_->faulted;
}

const LuaReport& LuaHost::fault() const {
    return impl_->fault;
}

size_t LuaHost::total_memory_in_use() {
    return g_total_in_use;
}

size_t LuaHost::memory_used() const {
    return impl_->used;
}

size_t LuaHost::memory_peak() const {
    return impl_->peak;
}

unsigned LuaHost::callback_errors() const {
    return impl_->callback_errors;
}

uint64_t LuaHost::last_instructions() const {
    return impl_->last_spent;
}

}  // namespace re
