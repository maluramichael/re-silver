// Magie und Effekte (engine/game/magic*, engine/scene/effects_*, docs/module-magie.md) ohne Fenster: Effektskripte
// aus fxscrdef.sct, Effektblätter und Geschossmodelle, Mana-Kosten, Geschoss trifft Ziel, Flächenzauber trifft
// mehrere, Heilung, Zeit, Effekt-Animation läuft durch und endet, Effekte aus Raumskripten, Zeichnen mit
// Verdeckung, Gegner mit Kugel, Bedienung, Determinismus.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>

#include "assets/game_data.h"
#include "assets/model.h"
#include "assets/room_data.h"
#include "assets/room_pak.h"
#include "audio/sound_table.h"
#include "check.h"
#include "core/file.h"
#include "game/damage.h"
#include "game/game_session.h"
#include "game/magic.h"
#include "game/magic_fx.h"
#include "game/magic_input.h"
#include "game/modern_input.h"
#include "gamedata/game_database.h"
#include "gfx/surface.h"
#include "scene/effects_particles.h"
#include "scene/effects_sprite.h"
#include "scene/room_scene.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

std::string fmt(const char* f, double a = 0, double b = 0, double c = 0, double d = 0) {
    char buf[320];
    std::snprintf(buf, sizeof(buf), f, a, b, c, d);
    return buf;
}

bool exists(const GameData& data, const std::string& rel) {
    try {
        MappedFile f(data.path(rel));
        return f.view().size > 0;
    } catch (...) {
        return false;
    }
}

int count(const MagicSystem& m, MagicEvent::Kind k, int32_t actor = 0) {
    int n = 0;
    for (const MagicEvent& e : m.events())
        if (e.kind == k && (!actor || e.actor == actor || e.other == actor)) ++n;
    return n;
}

// Raum mit David, Kugel ausgerüstet, ohne Gegner-KI. gno/boilarea: Lage "position" (-939, -481, 1068) liegt frei.
void setup(GameSession& s, int orb, int uses = 0) {
    s.start_in("gno/boilarea", 0);
    s.magic().enemy_ai = false;
    s.magic().give_orb(orb, uses);
    s.magic().equip(s.primary_actor()->handle, orb);
    s.tick();
    s.magic().clear_events();
}

Vec3 beside(const GameSession& s, float dx, float dz) {
    const Actor* d = s.primary_actor();
    Vec3 p = d->position + Vec3{dx, 0, dz}, g;
    if (s.room().mesh.ground(p, g)) p = g;
    return p;
}

}  // namespace

// fxscrdef.sct: acht Listen, Aufbau {Element, Befehle {op, Argument(e), Takt}, -1 -1 -1}, Befehl 6 mit vier
// Argumenten; Ton-Befehl 5 trifft Einträge in sfxdefs.sct mit passenden Namen.
SILVER_TEST_DATA(magic_fx_scripts) {
    GameData data(game_dir);
    const FxScriptTables& t = fx_scripts(data);
    check(t.loaded && t.warnings.empty(), fmt("fxscrdef.sct gelesen, %.0f Warnungen", double(t.warnings.size())));
    const size_t expect[] = {5, 9, 6, 11, 10, 6, 20, 37};
    const uint32_t element[] = {1, 16, 128, 32, 2, 8};
    size_t total = 0, terminated = 0, monotone = 0;
    std::map<int, int> ops;
    for (size_t k = 0; k < size_t(FxTable::Count); ++k) {
        const std::vector<FxScript>& v = t.tables[k];
        check(v.size() == expect[k],
              std::string(fx_table_gamevar(FxTable(k))) + fmt(": %.0f Skripte", double(v.size())));
        for (const FxScript& s : v) {
            ++total;
            if (s.terminated) ++terminated;
            bool mono = true;
            for (size_t i = 0; i < s.commands.size(); ++i) {
                ++ops[s.commands[i].op];
                if (i && s.commands[i].time < s.commands[i - 1].time) mono = false;
            }
            if (mono)
                ++monotone;
            else
                std::printf("     Takte nicht steigend: %s %zu\n", fx_table_gamevar(FxTable(k)), size_t(&s - &v[0]));
            if (k < 6 && s.element != element[k])
                check(false, std::string(fx_table_gamevar(FxTable(k))) + ": Element passt nicht zur Liste");
        }
    }
    check(total == 104 && terminated == total,
          fmt("%.0f Skripte, %.0f enden mit -1 -1 -1", double(total), double(terminated)));
    check(monotone == total, fmt("Takte steigen in %.0f von %.0f Skripten nie ab", double(monotone), double(total)));
    std::string opl;
    for (const auto& kv : ops) opl += " " + std::to_string(kv.first) + ":" + std::to_string(kv.second);
    std::printf("     Befehle (op:Anzahl):%s\n", opl.c_str());

    // Ton-Befehle: alle treffen einen Eintrag in sfxdefs.sct; Stichproben nach Namen.
    const SoundTable st = load_sound_table(data);
    int sounds = 0, found = 0;
    auto name_of = [&](int32_t v) -> std::string {
        const SoundEntry* e = st.entry(v >> 16, v & 0xffff);
        return e && !e->variants.empty() ? e->variants[0].name : std::string();
    };
    for (const auto& list : t.tables)
        for (const FxScript& s : list)
            for (const FxCommand& c : s.commands)
                if (c.op == 5 && !c.args.empty()) {
                    ++sounds;
                    if (!name_of(c.args[0]).empty()) ++found;
                }
    check(sounds > 0 && found == sounds, fmt("Befehl 5: %.0f von %.0f Tönen in sfxdefs.sct gefunden", found, sounds));
    const FxScript* lt = t.get(FxTable::AreaLightning, 4);
    bool thun = false;
    for (const FxCommand& c : lt ? lt->commands : std::vector<FxCommand>())
        if (c.op == 5) thun = thun || lower_ascii(name_of(c.args[0])) == "thunstrk";
    check(thun, "Blitzfläche 4: Ton thunstrk");
    const FxScript* la = t.get(FxTable::AreaLight, 0);
    check(la && fx_state_at(*la, 21).light == 7 && fx_state_at(*la, 100).light == 1 && la->length() == 101,
          "Lichtfläche 0: Licht 1 bis 7 und zurück in 100 Takten");
    const FxScript* fade = t.get(FxTable::CharGen, 8);
    check(fade && fx_state_at(*fade, 0).fade == 0 && fx_state_at(*fade, 84).fade == 7,
          "char_gen 8: Ausblenden 0 bis 7 in 84 Takten");
    const FxScript* storm = t.get(FxTable::Misc, 6);
    int maxl = 0;
    for (int k = 0; storm && k < storm->length(); ++k) maxl = std::max(maxl, fx_state_at(*storm, k).light);
    check(storm && maxl == 10, fmt("misc 6 (Gewitter): Lichtstufe bis %.0f", maxl));
}

// Effektblätter, Alpha-Tabellen, Geschossmodelle und Töne der Zauber sind da und lesbar.
SILVER_TEST_DATA(magic_assets) {
    GameData data(game_dir);
    EffectSprites sp(data);
    const char* sheets[] = {"direct",  "xplode",   "twinkle",  "equipfx", "alphaspr", "star",
                            "glass",   "critical", "orbs",     "misc",    "fireorb",  "iceorb",
                            "lifeorb", "lningorb", "earthorb", "acidorb", "timeorb",  "lightorb"};
    size_t frames = 0, programs = 0, halting = 0, looping = 0;
    for (const char* n : sheets) {
        const EffectSheet* s = sp.sheet(n);
        check(s && !s->frames.empty(), std::string("Effektblatt ") + n);
        if (!s) continue;
        frames += s->frames.size();
        for (const SpriteAnim& a : s->sheet.anims) {
            ++programs;
            (sprite_anim_ticks(a, s->frames.size()) >= 0 ? halting : looping)++;
        }
    }
    check(programs == halting + looping && programs > 0,
          fmt("%.0f Bilder, %.0f Programme: %.0f halten, %.0f Schleifen", double(frames), double(programs),
              double(halting), double(looping)));
    // alphaspr: Pixel sind Stufen 0 bis 15.
    if (const EffectSheet* a = sp.sheet("alphaspr")) {
        size_t opaque = 0, low = 0;
        std::map<int, size_t> high;
        for (const SpriteImage& im : a->frames)
            for (size_t i = 0; i < im.opaque.size(); ++i)
                if (im.opaque[i]) {
                    ++opaque;
                    if (im.image.pixels[i] < 16)
                        ++low;
                    else
                        ++high[im.image.pixels[i]];
                }
        std::string hl;
        for (const auto& kv : high) hl += " " + std::to_string(kv.first) + ":" + std::to_string(kv.second);
        std::printf("     alphaspr: Werte ab 16:%s\n", hl.c_str());
        check(opaque > 0 && high.size() <= 1 && low + (high.empty() ? 0 : high.begin()->second) == opaque,
              fmt("alphaspr: %.0f von %.0f deckenden Pixeln sind Stufen 0 bis 15, dazu ein Sonderwert", double(low),
                  double(opaque)));
    }
    const std::vector<AlphaMap>& maps = sp.alpha_maps();
    check(maps.size() == 8, fmt("alphamap.sct: %.0f Tabellen", double(maps.size())));
    if (maps.size() == 8) {
        const AlphaMapEntry& e = maps[0].entry[15];
        check(e.alpha == 15 && e.r == 255 && e.g == 238 && e.b == 0, "Tabelle 0 Stufe 15: Gelb (255, 238, 0)");
        check(maps[4].entry[15].mode == 3 && maps[2].entry[3].mode == 1, "Tabelle 4 Art 3, Tabelle 2 Art 1");
    }
    // Geschossmodelle der Kugeln (extra.sct über SpellInfo::projectiles) unter chars/items.
    const GameDatabase db = load_game_database(data);
    size_t models = 0, ok = 0;
    for (const SpellInfo& s : db.spells)
        for (const std::string& n : s.projectiles) {
            ++models;
            try {
                std::vector<uint8_t> b = read_file(data.path("chars/items/" + n + ".chr"));
                Model m = parse_model({b.data(), b.size()});
                if (!m.meshes.empty()) ++ok;
            } catch (...) {  // NOLINT(bugprone-empty-catch): ein unlesbares Modell zählt unten nicht als ok
            }
        }
    check(models >= 8 && ok == models, fmt("Geschossmodelle: %.0f von %.0f lesbar", double(ok), double(models)));
    // Töne der Zauber (Namen in magic.cpp).
    const char* wavs[] = {"fireball", "fireexp", "firarea1",  "iblaunch", "iceplode", "icea1",
                          "lifeheal", "liferes", "lcast",     "lstrike1", "thunstrk", "earth1",
                          "earthh1",  "eartha1", "acidl1",    "acidhit1", "acida2",   "time1",
                          "slow",     "time2a",  "lightbeam", "lighthit", "lightpt1"};
    int w = 0;
    for (const char* n : wavs) w += exists(data, sound_file(n));
    check(w == int(std::size(wavs)), fmt("Zaubertöne: %.0f von %.0f Dateien", w, double(std::size(wavs))));
    // Halbmesser der Flächenzauber aus damage.sct (Wort 6), zur Übersicht.
    GameSession s(data);
    s.start_in("gno/boilarea", 0);
    std::string radii;
    for (int o = 0; o < kOrbCount; ++o)
        radii += " " + std::string(orb_name(o)) + " " + std::to_string(int(s.magic().area_radius(o, 0)));
    std::printf("     Halbmesser Fläche Stufe 1:%s\n", radii.c_str());
}

// Mana-Kosten: Fern- und Flächenzauber ziehen die Kosten der Stufe ab (weapons.sct Wort 20), zu wenig Magie
// verhindert den Zauber.
SILVER_TEST_DATA(magic_cost) {
    GameData data(game_dir);
    GameSession s(data);
    setup(s, 0);
    MagicSystem& m = s.magic();
    const int32_t d = s.primary_actor()->handle;
    check(
        m.cost(0, 0, false) == 6 && m.cost(0, 0, true) == 18 && m.cost(0, 2, true) == 200 && m.cost(7, 0, true) == 250,
        "Kosten Feuer 6/18, Stufe 3 Fläche 200, Licht Fläche 250");
    const int mp0 = s.actor(d)->mp;
    check(mp0 == 37, fmt("David: Magie %.0f", mp0));
    check(m.cast(d, true, 0, Vec3()), "Flächenzauber gewirkt");
    check(s.actor(d)->mp == mp0 - 18, fmt("Magie nach Fläche: %.0f (erwartet %.0f)", s.actor(d)->mp, mp0 - 18));
    check(!m.cast(d, false, 0, beside(s, 300, 0)), "zweiter Zauber vor Ablauf der Abklingzeit abgelehnt");
    for (int i = 0; i < kCastCooldownTicks; ++i) s.tick();
    const int mp1 = s.actor(d)->mp;
    check(m.cast(d, false, 0, beside(s, 300, 0)), "Fernzauber auf einen Punkt");
    check(s.actor(d)->mp == mp1 - 6, fmt("Magie nach Fernzauber: %.0f (erwartet %.0f)", s.actor(d)->mp, mp1 - 6));
    s.actor_mut(d)->mp = 2;
    for (int i = 0; i < kCastCooldownTicks; ++i) s.tick();
    const int mp2 = s.actor(d)->mp;
    check(!m.cast(d, false, 0, beside(s, 300, 0)) && count(m, MagicEvent::Kind::Fizzle) == 1 && s.actor(d)->mp == mp2,
          "zu wenig Magie: kein Zauber, Magie unverändert");
    check(m.orb_uses(0) == 2, "zwei Einsätze gezählt");
    // Erholung: 0,5 + 0,02 x WISDOM (David 25) = 1,0 Punkte je Sekunde.
    const int before = s.actor(d)->mp;
    for (int i = 0; i < 5 * kTicksPerSecond; ++i) s.tick();
    check(s.actor(d)->mp == before + 5, fmt("Erholung in 5 s: %.0f Punkte", s.actor(d)->mp - before));
}

// Geschoss trifft Ziel: Feuerball fliegt zum Gegner und zieht Lebenspunkte ab; Stufe aus den Einsätzen.
SILVER_TEST_DATA(magic_projectile_hits) {
    GameData data(game_dir);
    GameSession s(data);
    setup(s, 0);
    MagicSystem& m = s.magic();
    const int32_t d = s.primary_actor()->handle;
    const int32_t e = m.spawn_enemy("fsgrunt", beside(s, 500, 0));
    const int hp0 = s.actor(e)->hp;
    check(hp0 > 0, fmt("Grunt: Leben %.0f", hp0));
    check(m.cast(d, false, e, Vec3()), "Fernzauber auf den Grunt");
    int hit_tick = -1, max_proj = 0;
    for (int i = 0; i < 80 && hit_tick < 0; ++i) {
        s.tick();
        max_proj = std::max(max_proj, int(m.projectiles().size()));
        if (count(m, MagicEvent::Kind::Hit, e)) hit_tick = i;
    }
    check(max_proj == 1, "ein Geschoss in der Luft");
    check(hit_tick > kCastDelayTicks && hit_tick < kCastDelayTicks + 30, fmt("Treffer nach %.0f Takten", hit_tick));
    const Actor* a = s.actor(e);
    check(a && a->hp < hp0, fmt("Leben des Grunts %.0f -> %.0f", hp0, a ? a->hp : -1));
    check(m.projectiles().empty(), "Geschoss nach dem Treffer weg");
    bool impact = false;
    for (const Effect& fx : m.effects()) impact = impact || fx.source.find("Einschlag") != std::string::npos;
    check(impact, "Einschlagbild läuft");
    // Stufe: nach 20 Einsätzen ist Stufe 2 wählbar (rules::kOrbUsesPerLevel), F2 wählt sie.
    m.give_orb(0, 20);
    s.submit(Command::select_orb(-1, 1));
    s.tick();
    check(m.level(d) == 1, "Stufe 2 nach 20 Einsätzen");
    s.submit(Command::select_orb(-1, 2));
    s.tick();
    check(m.level(d) == 1, "Stufe 3 noch gesperrt");
}

// Flächenzauber trifft mehrere: drei Gegner im Halbmesser, einer draußen.
SILVER_TEST_DATA(magic_area_hits_many) {
    GameData data(game_dir);
    GameSession s(data);
    setup(s, 0);
    MagicSystem& m = s.magic();
    const int32_t d = s.primary_actor()->handle;
    const float r = m.area_radius(0, 0);
    std::vector<int32_t> in;
    in.push_back(m.spawn_enemy("fsgrunt", beside(s, 150, 0)));
    in.push_back(m.spawn_enemy("fsgrunt", beside(s, -150, 60)));
    in.push_back(m.spawn_enemy("fsgrunt", beside(s, 0, -160)));
    const int32_t out = m.spawn_enemy("fsgrunt", beside(s, r + 400, 0));
    std::map<int32_t, int> hp;
    for (const auto& kv : s.actors()) hp[kv.first] = kv.second.hp;
    check(m.cast(d, true, 0, Vec3()), fmt("Feuerfläche, Halbmesser %.0f", r));
    for (int i = 0; i <= kCastDelayTicks + 1; ++i) s.tick();
    int hurt = 0;
    for (int32_t h : in) hurt += s.actor(h) && s.actor(h)->hp < hp[h];
    check(hurt == 3 && count(m, MagicEvent::Kind::AreaHit) == 3,
          fmt("%.0f von 3 Gegnern im Halbmesser getroffen", hurt));
    check(s.actor(out)->hp == hp[out], "Gegner außerhalb unversehrt");
    check(s.actor(d)->hp == hp[d], "Zaubernder unversehrt");
    bool area = false, script = false;
    for (const Effect& fx : m.effects()) {
        area = area || (fx.kind == Effect::Kind::Emitter && fx.emitter.name == "AREA");
        script = script || fx.kind == Effect::Kind::Script;
    }
    check(area && script, "Flächeneffekt und Effektskript area_fire laufen");
    // Ein Gegner bis 0: Todesanimation, dann verlässt er den Raum.
    DamageInfo kill;
    kill.amount = 1000;
    const DamageResult res = apply_damage(s, in[0], kill);
    check(res.killed && is_defeated(s, in[0]), "Gegner besiegt");
    for (int i = 0; i < 200 && s.actor(in[0]); ++i) s.tick();
    check(!s.actor(in[0]), "besiegter Gegner hat den Raum verlassen");
}

// Heilung: Lebenszauber ohne Ziel wirkt auf den Zaubernden, höchstens bis zum Höchstwert; Fläche heilt die Gruppe.
SILVER_TEST_DATA(magic_heal) {
    GameData data(game_dir);
    GameSession s(data);
    setup(s, 2);
    s.add_hero("hsekune");
    MagicSystem& m = s.magic();
    const int32_t d = s.primary_actor()->handle;
    const int32_t sek = s.party()[1].handle;
    DamageInfo hurt;
    hurt.amount = 50;
    apply_damage(s, d, hurt);
    apply_damage(s, sek, hurt);
    const int hp0 = s.actor(d)->hp;
    check(hp0 == s.actor(d)->hp_max - 50, fmt("David verwundet: %.0f von %.0f", hp0, s.actor(d)->hp_max));
    check(m.cost(2, 0, false) == 40, "Lebenszauber kostet 40");
    s.actor_mut(d)->mp = 200, s.actor_mut(d)->mp_max = 200;
    check(m.cast(d, false, 0, Vec3()), "Lebenszauber auf sich");
    for (int i = 0; i < 20; ++i) s.tick();
    check(s.actor(d)->hp == hp0 + kLifeHeal[0],
          fmt("geheilt auf %.0f (erwartet %.0f)", s.actor(d)->hp, hp0 + kLifeHeal[0]));
    for (int i = 0; i < kCastCooldownTicks; ++i) s.tick();
    const int sek0 = s.actor(sek)->hp;
    check(m.cast(d, true, 0, Vec3()), "Lebensfläche");
    for (int i = 0; i < 20; ++i) s.tick();
    check(s.actor(sek)->hp > sek0 && s.actor(d)->hp == std::min(s.actor(d)->hp_max, hp0 + 2 * kLifeHeal[0]),
          fmt("Fläche heilt Sekune %.0f -> %.0f und David", sek0, s.actor(sek)->hp));
    check(count(m, MagicEvent::Kind::Heal) >= 3, "drei Heilungen");
}

// Zeitzauber verlangsamt das Ziel und läuft ab.
SILVER_TEST_DATA(magic_time) {
    GameData data(game_dir);
    GameSession s(data);
    setup(s, 6);
    MagicSystem& m = s.magic();
    const int32_t d = s.primary_actor()->handle;
    const int32_t e = m.spawn_enemy("fsgrunt", beside(s, 300, 0));
    check(m.cast(d, false, e, Vec3()), "Zeitzauber auf den Grunt");
    int t = 0;
    for (; t < 60 && s.actor(e)->time_scale == 1.0f; ++t) s.tick();
    check(s.actor(e)->time_scale == kTimeScale[0],
          fmt("verlangsamt auf %.2f nach %.0f Takten", s.actor(e)->time_scale, t));
    for (int i = 0; i < kTimeTicks[0] + 2; ++i) s.tick();
    check(s.actor(e)->time_scale == 1.0f, "Verlangsamung abgelaufen");
}

// Effekt-Animation läuft durch und endet: xplode Animation 0 (8 Bilder, Verzögerung 4, Halt) zeigt die Bilder 0 bis 7
// und verschwindet nach 32 Animationstakten = 11 Logiktakten; eine Schleife (direct 0) endet nie von selbst.
SILVER_TEST_DATA(magic_effect_anim_ends) {
    GameData data(game_dir);
    GameSession s(data);
    setup(s, 0);
    MagicSystem& m = s.magic();
    SpriteLook l;
    l.sheet = "xplode";
    l.anim = 0;
    check(m.look_ticks(l) == 11, fmt("xplode 0: %.0f Logiktakte", double(m.look_ticks(l))));
    std::set<int> seen;
    for (int t = 0; t < 11; ++t) seen.insert(m.look_frame(l, t));
    check(seen.size() == 8 && *seen.begin() == 0 && *seen.rbegin() == 7,
          fmt("Bilder 0 bis 7 gezeigt (%.0f verschiedene)", double(seen.size())));
    const int32_t h = m.add_sprite(l, beside(s, 0, 0));
    int alive = 0;
    for (int t = 0; t < 30; ++t) {
        bool found = false;
        for (const Effect& e : m.effects()) found = found || e.handle == h;
        if (!found) break;
        ++alive;
        s.tick();
    }
    check(alive == 11, fmt("Effekt lebt %.0f Takte", alive));
    SpriteLook loop;
    loop.sheet = "direct";
    loop.anim = 0;
    check(m.look_ticks(loop) == -1, "direct 0 ist eine Schleife");
    const int32_t h2 = m.add_sprite(loop, beside(s, 0, 0), 0, true);
    for (int t = 0; t < 50; ++t) s.tick();
    bool still = false;
    for (const Effect& e : m.effects()) still = still || e.handle == h2;
    check(still && m.remove_effect(h2), "Schleife läuft, bis sie entfernt wird");
    s.tick();
    still = false;
    for (const Effect& e : m.effects()) still = still || e.handle == h2;
    check(!still, "entfernt");
}

// Effekte aus Raumskripten: gno/boilarea ruft play_3d_fx("DRIP") mit einer Liste von 6 Quellen, rain/aftsroad
// RAIN mit zwei Ecken; die Teilchen ergeben Striche im Bild.
SILVER_TEST_DATA(magic_script_effects) {
    GameData data(game_dir);
    const char* rooms[] = {"gno/boilarea", "rain/aftsroad", "verdante/burntedg", "rain/aftsquar"};
    std::map<std::string, int> names;
    for (const char* room : rooms) {
        GameSession s(data);
        s.start_in(room, 0);
        s.magic().enemy_ai = false;
        size_t drip_points = 0, rain_points = 0;
        int max_light = 0;
        float light = 1.0f;
        const int ticks = std::string(room) == "rain/aftsroad" ? 1500 : 600;
        for (int t = 0; t < ticks; ++t) {
            for (const Effect& e : s.magic().effects()) {
                if (e.kind == Effect::Kind::Emitter && e.source.find("play_3d_fx") == 0) {
                    ++names[e.emitter.name];
                    if (e.emitter.name == "DRIP") drip_points = e.emitter.points.size();
                    if (e.emitter.name == "RAIN") rain_points = e.emitter.points.size();
                }
                if (e.kind == Effect::Kind::Script) max_light = 1;
            }
            light = std::max(light, s.magic().light_factor());
            s.tick();
        }
        std::printf("     %s: Effekte %zu, Licht bis %.2f, Effekt-Aufrufe 244:%llu 246:%llu 64:%llu 232:%llu\n", room,
                    s.magic().effects().size(), light,
                    (unsigned long long)(s.handled_counts().count(244) ? s.handled_counts().at(244) : 0),
                    (unsigned long long)(s.handled_counts().count(246) ? s.handled_counts().at(246) : 0),
                    (unsigned long long)(s.handled_counts().count(64) ? s.handled_counts().at(64) : 0),
                    (unsigned long long)(s.handled_counts().count(232) ? s.handled_counts().at(232) : 0));
        if (std::string(room) == "gno/boilarea")
            check(drip_points == 6, fmt("boilarea: DRIP mit %.0f Quellen", double(drip_points)));
        if (std::string(room) == "rain/aftsroad") {
            check(rain_points == 2, fmt("aftsroad: RAIN mit %.0f Ecken", double(rain_points)));
            // Skript 12: nach scene_counter 600 und 400 bis 600 Takten apply_effect_on_char(misc_fx_scripts, 6):
            // Gewitterblitz über die Lichtstufe.
            check(s.handled_counts().count(246) && light > 1.5f, fmt("aftsroad: Gewitterblitz, Licht bis %.2f", light));
        }
        (void)max_light;
    }
    std::string nl;
    for (const auto& kv : names) nl += " " + kv.first;
    std::printf("     gesehene 3D-Effekte:%s\n", nl.c_str());
    check(names.count("DRIP") && names.count("RAIN") && names.count("FIRE"), "DRIP, RAIN und FIRE aus Raumskripten");

    // Teilchen zeichnen: RAIN in aftsroad ergibt Striche, die ins Bild fallen.
    std::vector<uint8_t> pak_file = read_file(data.room_pak("rain/aftsroad"));
    RoomPak pak = parse_room_pak({pak_file.data(), pak_file.size()});
    RoomData rd = parse_room_data(pak);
    RoomScene scene(pak, rd);
    EffectSprites sp(data);
    ParticleEmitter rain;
    rain.name = "RAIN";
    rain.points = {Vec3{-1300, 1250, 1875}, Vec3{525, 1250, -3100}};
    rain.age = 50;
    std::vector<EffectSprite> sprites;
    std::vector<EffectLine> lines;
    build_particles(rain, sp, &rd.geometry, sprites, lines);
    Surface img(640, 480);
    scene.draw(img, 0, 0, {});
    const EffectStats st = draw_effects(img, scene, 0, 0, sprites, lines, &sp.alpha_maps(), sp.palette());
    check(lines.size() >= 180 && st.pixels > 500, fmt("Regen: %.0f Striche, %.0f Pixel, %.0f verdeckt",
                                                      double(lines.size()), double(st.pixels), double(st.hidden)));
    // Dieselbe Lage zum selben Takt ergibt dieselben Teilchen.
    std::vector<EffectSprite> s2;
    std::vector<EffectLine> l2;
    build_particles(rain, sp, &rd.geometry, s2, l2);
    bool same = l2.size() == lines.size();
    for (size_t i = 0; same && i < l2.size(); ++i) same = l2[i].a.x == lines[i].a.x && l2[i].a.y == lines[i].a.y;
    check(same, "Teilchen ohne Zustand: gleich bei gleichem Alter");
}

// Zeichnen: ein Billboard an einer freien Lage wird gezeichnet, hinter dem Kessel von gno/boilarea verdeckt;
// additiv auf Schwarz ergibt die Farbe des Bilds.
SILVER_TEST_DATA(magic_draw_occlusion) {
    GameData data(game_dir);
    std::vector<uint8_t> pak_file = read_file(data.room_pak("gno/boilarea"));
    RoomPak pak = parse_room_pak({pak_file.data(), pak_file.size()});
    RoomData rd = parse_room_data(pak);
    RoomScene scene(pak, rd);
    EffectSprites sp(data);
    const EffectSheet* tw = sp.sheet("twinkle");
    check(tw != nullptr, "twinkle.spr");
    if (!tw) return;
    EffectSprite e;
    e.sheet = tw;
    e.frame = 4;
    e.blend = EffectBlend::Add;
    e.scale = 3.0f;
    // Freie Lage "position" (docs/module-szene.md) und Startplatz von nimp hinter dem Kessel (-740, -480, 775).
    e.pos = {-939, -400, 1068};
    Surface img(640, 480);
    scene.draw(img, 0, 0, {});
    const EffectStats free_st = draw_effects(img, scene, 0, 0, {e}, {}, nullptr, sp.palette());
    e.pos = {-740, -420, 775};
    const EffectStats hid = draw_effects(img, scene, 0, 0, {e}, {}, nullptr, sp.palette());
    check(free_st.pixels > 50 && free_st.hidden == 0,
          fmt("frei: %.0f Pixel, %.0f verdeckt", double(free_st.pixels), double(free_st.hidden)));
    check(hid.hidden > hid.pixels,
          fmt("hinter dem Kessel: %.0f verdeckt, %.0f sichtbar", double(hid.hidden), double(hid.pixels)));
    // Licht hellt auf.
    Surface a(640, 480), b(640, 480);
    scene.draw(a, 0, 0, {});
    scene.draw(b, 0, 0, {});
    apply_room_light(b, scene, 1.8f);
    double sa = 0, sb = 0;
    for (int i = 0; i < 640 * 480; ++i) sa += a.pixels()[i] & 0xff, sb += b.pixels()[i] & 0xff;
    check(sb > sa * 1.3, fmt("Lichtstufe hellt auf: Blau-Summe %.0f -> %.0f", sa, sb));
}

// Gegner mit Kugel zaubern (chartemp.sct: Kugel unter den Gegenständen, eigene Regel für den Zeitpunkt).
SILVER_TEST_DATA(magic_enemy_cast) {
    GameData data(game_dir);
    GameSession s(data);
    s.start_in("gno/boilarea", 0, 2);  // Zustand 2: ohne die Tür-Szene des ersten Besuchs (game_group_walk)
    MagicSystem& m = s.magic();
    const GameDatabase& db = m.db();
    int casters = 0;
    std::string names;
    for (const EnemyType& t : db.enemies) {
        bool orb = false;
        for (const EnemyItem& it : t.items) orb = orb || (it.item >= 0 && it.item < kOrbCount);
        if (orb) ++casters, names += " " + t.long_name;
    }
    std::printf("     Gegner mit Kugel:%s\n", names.c_str());
    check(casters == 21, fmt("%.0f Gegnertypen tragen eine Kugel", casters));
    const int32_t e = m.spawn_enemy("faflayer", beside(s, 400, 0));
    const int32_t d = s.primary_actor()->handle;
    m.clear_events();
    int t = 0;
    for (; t < 200 && !count(m, MagicEvent::Kind::Hit, d); ++t) s.tick();
    bool cast = false;
    for (const MagicEvent& ev : m.events())
        cast = cast || (ev.kind == MagicEvent::Kind::Cast && ev.actor == e && ev.orb == 5);
    check(cast, "Säure-Flayer wirkt Säure");
    check(count(m, MagicEvent::Kind::Hit, d) > 0 && s.actor(d)->hp < s.actor(d)->hp_max,
          fmt("David getroffen nach %.0f Takten, Leben %.0f", t, s.actor(d)->hp));
}

namespace {

// One press of a key in the modern scheme.
std::vector<Command> modern_keys(const GameSession& s, int key, const KeyBindings& keys = KeyBindings(),
                                 bool ctrl = false) {
    InputFrame f;
    f.ui.key_pressed[key] = true;
    f.ctrl = ctrl;
    std::vector<Command> list;
    MagicInput input(MagicInput::Scheme::Modern);
    input.set_keys(keys);
    input.update(f, s, list);
    return list;
}

// A plain digit selects a hero, with Ctrl it chooses an orb and nothing else.
void check_modern_digits(const GameSession& s) {
    check(modern_keys(s, '2').empty(), "modern: a plain 2 chooses no orb");
    const std::vector<Command> orb = modern_keys(s, '2', KeyBindings(), true);
    check(orb.size() == 1 && orb[0].kind == Command::Kind::SelectOrb && orb[0].orb == 1,
          "modern: Ctrl plus 2 wählt Eis");
    InputFrame f;
    f.ui.key_pressed['2'] = true;
    const auto selects = [&](bool ctrl) {
        f.ctrl = ctrl;
        ModernInput heroes;
        std::vector<Command> list;
        heroes.update(f, s, list);
        return std::count_if(list.begin(), list.end(),
                             [](const Command& c) { return c.kind == Command::Kind::SelectHero; });
    };
    check(selects(true) == 0, "modern: Ctrl plus 2 selects no hero");
    check(selects(false) == 1, "modern: a plain 2 selects the second hero");
}

// G casts around the hero, E holds only the shield, rebound keys cast.
void check_modern_spell_keys(const GameSession& s) {
    const std::vector<Command> area = modern_keys(s, 'G');
    check(area.size() == 1 && area[0].kind == Command::Kind::CastSpell && area[0].area, "modern: G casts around");
    check(modern_keys(s, 'E').empty(), "modern: E only holds the shield, it casts nothing");
    KeyBindings bound;
    bound.assign(KeyAction::CastTarget, 'V');
    bound.assign(KeyAction::CastArea, 'B');
    check(modern_keys(s, 'Q', bound).empty() && modern_keys(s, 'G', bound).empty(),
          "modern: the old keys are free after rebinding");
    const std::vector<Command> target = modern_keys(s, 'V', bound), around = modern_keys(s, 'B', bound);
    check(target.size() == 1 && !target[0].area && around.size() == 1 && around[0].area, "modern: rebound keys cast");
}

}  // namespace

// Bedienung: Strg plus Klick auf einen Gegner wirkt den Fernzauber auf ihn, auf den Helden die Fläche; ohne Kugel
// gehört der Klick nicht der Magie. Modern: Strg und 1 bis 8 wählt, Q zielt auf den Gegner vorn, G wirkt die Fläche.
SILVER_TEST_DATA(magic_input) {
    GameData data(game_dir);
    GameSession s(data);
    setup(s, 3);
    MagicSystem& m = s.magic();
    const Actor* d = s.primary_actor();
    const int32_t e = m.spawn_enemy("fsgrunt", beside(s, 350, 0));
    float ex, ey, dd, hx, hy;
    s.room().projection.project(s.actor(e)->position + Vec3{0, kChestHeight, 0}, ex, ey, dd);
    s.room().projection.project(d->position + Vec3{0, kChestHeight, 0}, hx, hy, dd);
    InputFrame in;
    in.ctrl = true;
    in.ui.left_pressed = in.ui.left_down = true;
    in.ui.mouse_x = int(ex) - s.scroll_x(), in.ui.mouse_y = int(ey) - s.scroll_y();
    MagicInput mi;
    std::vector<Command> out;
    check(mi.update(in, s, out) && out.size() == 1 && out[0].kind == Command::Kind::CastSpell && !out[0].area &&
              out[0].target_actor == e && mi.cursor() == 34,
          "Strg plus Klick auf den Gegner: Fernzauber, Hand rot");
    out.clear();
    in.ui.mouse_x = int(hx) - s.scroll_x(), in.ui.mouse_y = int(hy) - s.scroll_y();
    check(mi.update(in, s, out) && out.size() == 1 && out[0].area && mi.cursor() == 33,
          "auf den Helden: Fläche, Hand grün");
    out.clear();
    m.equip(d->handle, -1);
    check(!mi.update(in, s, out) && out.empty(), "ohne Kugel: Klick bleibt beim Kampf");
    check_modern_digits(s);
    m.equip(d->handle, 3);
    s.actor_mut(d->handle)->yaw = 90;  // Blick nach +x, der Gegner steht bei +350
    check_modern_spell_keys(s);
    const std::vector<Command> q = modern_keys(s, 'Q');
    check(q.size() == 1 && q[0].target_actor == e, "modern: Q zielt auf den Gegner vorn");
    // Befehlsweg: CastSpell über die Session.
    s.submit(q[0]);
    for (int i = 0; i < 20; ++i) s.tick();
    check(count(m, MagicEvent::Kind::Cast) == 1 && count(m, MagicEvent::Kind::Hit, e) == 1,
          "Blitz über Befehl gewirkt und getroffen");
}

// Determinismus: zwei Läufe mit denselben Zaubern ergeben denselben Zustand.
SILVER_TEST_DATA(magic_determinism) {
    GameData data(game_dir);
    uint64_t h[2];
    for (int run = 0; run < 2; ++run) {
        GameSession s(data);
        setup(s, 4);
        const int32_t e = s.magic().spawn_enemy("fsgrunt", beside(s, 400, 100));
        s.submit(Command::cast(false, e));
        for (int i = 0; i < 40; ++i) s.tick();
        s.submit(Command::cast(true));
        for (int i = 0; i < 40; ++i) s.tick();
        h[run] = s.state_hash();
    }
    check(h[0] == h[1], "gleiche Zauber, gleicher Zustand");
}
