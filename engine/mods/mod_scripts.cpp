#include "mods/mod_scripts.h"

#include <algorithm>
#include <exception>

#include "core/file.h"
#include "core/log.h"
#include "mods/mod_api.h"
#include "re/lua_host.h"

namespace silver::mods {

namespace {

// Zufall eines Mods (engine.random): xorshift32, aus Startwert, Mod-Nummer und Takt der Sitzung abgeleitet. Mit dem
// Zufall von Kampf und Magie hat er nichts zu tun, ein Mod verschiebt dort keine Würfe.
class ModRandom {
public:
    explicit ModRandom(uint32_t seed) : state_(seed == 0 ? 0x9e3779b9u : seed) {}
    uint32_t next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_;
    }

private:
    uint32_t state_;
};

std::string strip_bom_text(const std::vector<uint8_t>& raw) {
    const size_t start = (raw.size() >= 3 && raw[0] == 0xEF && raw[1] == 0xBB && raw[2] == 0xBF) ? 3 : 0;
    return std::string(raw.begin() + static_cast<std::ptrdiff_t>(start), raw.end());
}

}  // namespace

struct ModScript {
    std::string name;
    ModRandom random;
    ApiContext context;
    std::unique_ptr<re::LuaHost> host;
    explicit ModScript(uint32_t seed) : random(seed) {}
};

struct ModScripts::Impl {
    ModState* state = nullptr;
    std::vector<std::string> keys;
    std::vector<std::unique_ptr<ModScript>> scripts;
    std::vector<ModText> texts;
    std::vector<std::string> messages, output;
    size_t failed_to_load = 0;

    void note(const std::string& text) {
        messages.push_back(text);
        log_line("Mod script: %s", text.c_str());
    }

    bool load_source(const ModInfo& mod, std::string& source) {
        try {
            source = strip_bom_text(read_file(path_join(mod.dir, mod.script)));
            return true;
        } catch (const std::exception& e) {
            ++failed_to_load;
            note(mod.name + ": " + e.what());
            return false;
        }
    }

    re::LuaHostOptions options_for(const ModInfo& mod, ModScript& script) {
        re::LuaHostOptions o;
        o.name = mod.name;
        o.api_version = kLuaApiVersion;
        o.known_events.assign(kModEvents, kModEvents + kModEventCount);
        ModRandom* rng = &script.random;
        o.random = [rng]() { return rng->next(); };
        Impl* self = this;
        const std::string name = mod.name;
        o.log = [self, name](const std::string& line) {
            if (self->output.size() < 1000) self->output.push_back(name + ": " + line);
            log_line("Mod %s: %s", name.c_str(), line.c_str());
        };
        o.report = [self, name](const re::LuaReport& r) {
            const char* what = r.kind == re::LuaFault::InstructionLimit ? "instruction limit exceeded"
                               : r.kind == re::LuaFault::MemoryLimit    ? "memory limit exceeded"
                                                                        : "error";
            self->note(name + " stopped (" + what + ", " + r.where + "): " + r.message);
        };
        return o;
    }

    void add(const ModInfo& mod, size_t index, uint32_t seed) {
        std::string source;
        if (!load_source(mod, source)) return;
        auto script = std::make_unique<ModScript>(seed * 2654435761u + uint32_t(index + 1) * 40503u);
        script->name = mod.name;
        script->context.state = state;
        script->context.texts = &texts;
        script->host = std::make_unique<re::LuaHost>(options_for(mod, *script));
        if (script->host->usable()) {
            register_api(*script->host, script->context);
            script->host->load_script(mod.script, source);
        }
        scripts.push_back(std::move(script));
    }

    size_t emit(const char* event, const std::vector<re::LuaValue>& args) {
        size_t called = 0;
        for (const auto& s : scripts)
            if (s->host->usable() && s->host->handler_count(event) > 0) called += s->host->emit(event, args).called;
        return called;
    }
};

ModScripts::ModScripts(const ModSet& set, ModState& state, uint32_t seed, std::vector<std::string> keys)
    : impl_(new Impl) {
    impl_->state = &state;
    impl_->keys = std::move(keys);
    const std::vector<ModInfo>& list = set.mods();
    // Der unterste Mod zuerst: der oberste (der bei Dateien gewinnt) kommt bei jedem Ereignis zuletzt an die Reihe.
    for (size_t k = list.size(); k-- > 0;) {
        const ModInfo& mod = list[k];
        if (mod.script.empty()) continue;
        if (!mod.script_ok) {
            ++impl_->failed_to_load;
            impl_->note(mod.name + ": " + mod.note);
            continue;
        }
        impl_->add(mod, k, seed);
    }
    if (!impl_->scripts.empty() || impl_->failed_to_load > 0)
        log_line("Mod scripts: %zu running, %zu stopped", running(), stopped());
}

ModScripts::~ModScripts() = default;

void ModScripts::begin_step() {
    impl_->texts.clear();
}

void ModScripts::game_start() {
    impl_->emit("on_game_start", {});
}

void ModScripts::room_enter(const std::string& room) {
    impl_->emit("on_room_enter", {re::LuaValue::make_text(room)});
}

void ModScripts::enemy_killed(const std::string& enemy_id) {
    impl_->emit("on_enemy_killed", {re::LuaValue::make_text(enemy_id)});
}

void ModScripts::hero_hit(const std::string& hero_id, int damage) {
    impl_->emit("on_hero_hit", {re::LuaValue::make_text(hero_id), re::LuaValue::make_int(damage)});
}

void ModScripts::hero_died(const std::string& hero_id) {
    impl_->emit("on_hero_died", {re::LuaValue::make_text(hero_id)});
}

void ModScripts::tick(int64_t tick) {
    impl_->emit("on_tick", {re::LuaValue::make_int(tick)});
}

void ModScripts::key(const std::string& name) {
    if (std::find(impl_->keys.begin(), impl_->keys.end(), name) == impl_->keys.end()) return;
    impl_->emit("on_key", {re::LuaValue::make_text(name)});
}

const std::vector<ModText>& ModScripts::texts() const {
    return impl_->texts;
}

size_t ModScripts::running() const {
    return size_t(std::count_if(impl_->scripts.begin(), impl_->scripts.end(),
                                [](const std::unique_ptr<ModScript>& s) { return s->host->usable(); }));
}

size_t ModScripts::stopped() const {
    return impl_->failed_to_load + (impl_->scripts.size() - running());
}

const std::vector<std::string>& ModScripts::messages() const {
    return impl_->messages;
}

const std::vector<std::string>& ModScripts::output() const {
    return impl_->output;
}

}  // namespace silver::mods
