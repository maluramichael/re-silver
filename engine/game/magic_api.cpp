// Skriptfunktionen für Effekte (docs/module-magie.md, Abschnitt Skriptfunktionen). Gehören zu GameApiImpl
// (engine/game/game_api_impl.h), stehen aber hier, damit der Baustein Magie die gemeinsame Datei
// game_api_impl.cpp nicht anfassen muss. Namen und Argumentnamen nach silver-sct docs/catalog/functions.md und
// func_refs/64, 232, 244, 246, 286 (nur gelesen); Deutung der Argumente an den Fundstellen in den Raumskripten.
#include <cctype>

#include "core/log.h"
#include "game/game_api_impl.h"
#include "game/game_session.h"
#include "game/magic.h"
#include "script/vm.h"

namespace silver::game {

namespace {
std::string upper(std::string s) {
    for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
}  // namespace

// 64 set_door_particle_effect(Tür, Stärke, Art 0 bis 3, Dauer oder -1): 15 Aufrufe, Stärke 1 bis 8, Art 0 bis 2,
// Dauer -1 (14-mal) und 100 (towngate). Teilchen an der Mitte der Türfläche (vermutet: Hinweis auf eine
// magische Tür).
int32_t GameApiImpl::set_door_particle_effect(int32_t door, int32_t intensity, int32_t type, int32_t time) {
    handled(64);
    if (!s_.has_room()) return 0;
    return s_.magic().door_particles(door, intensity, type, time);
}

// 30 char_cast_at_char(Figur, Ziel): die Figur wirkt ihre Kugel auf das Ziel (Exe 0x451090: Auftrag 0x47ce40 mit
// Art 2 und Ziel, 31 dasselbe mit einer Lage). palace/s_throne wartet danach, bis William weg ist.
int32_t GameApiImpl::fn_30(int32_t a0, int32_t a1) {
    handled(30);
    const Actor* c = actor(a0);
    const Actor* t = actor(a1);
    if (!c || !t) return 0;
    int orb = -1, level = 0;
    s_.sinks_.items->actor_orb(c->handle, orb, level);
    s_.magic().cast_scripted(c->handle, t->handle, orb, level);
    return 0;
}

// 232 play_tele_effect_at_pos(Lage, 0): 20 Aufrufe, immer mit 0; Rückgabe wird mit remove_effect (286) beendet
// (atro4, nether, s_throne). Teleport: Lichtblitz und aufsteigendes Funkeln (eigene Darstellung).
int32_t GameApiImpl::play_tele_effect_at_pos(int32_t position_ptr, int32_t) {
    handled(232);
    Vec3 p;
    if (!resolve_pos(position_ptr, p)) return 0;
    return s_.magic().play_tele_effect(p);
}

// 244 play_3d_fx(Name, Lage 1, Lage 2 oder 0, Zahl): 99 Aufrufe. Lage 1 ist eine Lage oder, bei DRIP in
// gno/boilarea, eine Liste von Zeigern auf Lagen ({VAR_22, ..., VAR_27, ...}); Lage 2 ist bei RAIN und SNOW die
// zweite Ecke des Regenquaders (aftsroad: {-1300, 1250, 1875} und {525, 1250, -3100}), bei SJET eine Richtung
// ({0, 100, 0}, {-47, 89, 0}).
int32_t GameApiImpl::play_3d_fx(int32_t fx_name, int32_t p1, int32_t p2, int32_t duration) {
    handled(244);
    const std::string name = upper(str(fx_name));
    std::vector<Vec3> points;
    Vec3 dir;
    if (vm().is_data_address(p1) && vm().is_data_address(vm().read_word(p1, 0))) {
        for (int i = 0; i < 64; ++i) {
            const int32_t q = vm().read_word(p1, i);
            Vec3 v;
            if (!vm().is_data_address(q) || !resolve_pos(q, v)) break;
            points.push_back(v);
        }
    } else {
        Vec3 v;
        if (resolve_pos(p1, v)) points.push_back(v);
    }
    Vec3 v2;
    if (p2 && resolve_pos(p2, v2)) {
        if (name == "SJET")
            dir = v2;
        else
            points.push_back(v2);
    }
    if (points.empty()) {
        log_line("play_3d_fx %s: keine Lage", name.c_str());
        return 0;
    }
    return s_.magic().play_3d_fx(name, points, dir, duration);
}

// 246 apply_effect_on_char(Liste, Nummer, 0, Figur oder 0): Liste ist eine der Spielvariablen *_fx_scripts
// (fxscrdef.sct); misc_fx_scripts 6 in den Regenräumen ohne Figur (Lichtblitz), char_gen_fx_scripts 8 auf
// "fade_chronicler" (Ausblenden), 18 auf David.
int32_t GameApiImpl::apply_effect_on_char(int32_t src_fx_ptr, int32_t set, int32_t, int32_t char_ptr) {
    handled(246);
    FxTable t;
    if (!MagicSystem::fx_table_of(src_fx_ptr, t)) return 0;
    const Actor* a = actor(char_ptr);
    return s_.magic().apply_effect_script(t, set, a ? a->handle : 0);
}

// 286 remove_effect(Kennung aus 232 oder 244).
int32_t GameApiImpl::remove_effect(int32_t effect_ptr) {
    handled(286);
    return s_.magic().remove_effect(effect_ptr) ? 1 : 0;
}

}  // namespace silver::game
