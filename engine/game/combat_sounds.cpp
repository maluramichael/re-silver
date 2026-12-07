// Kampfgeräusche (docs/module-kampf.md, Abschnitt Töne). Welche Datei das Original zu welchem Treffer spielt, steht
// in keinem Skript (die Figurenskripte nennen keine Töne, sfxdefs.sct hat nur Satz 13 mit einzelnen Treffern wie
// "swrdatt3" und "davehit1"); vermutet ist die Zuordnung nach den Dateinamen unter sound/: swrdatt1 bis 3
// (Schwerthieb), swrdhit1 bis 3 (Treffer), swrdblk1 bis 4 (Schild), davehit1 bis 5 (David getroffen), granhit1 bis 4
// (Großvater), sgrdhit/sgrddie (Silvers Grunts und Wachen), imphit/impdie und so weiter. Die Wahl unter mehreren
// Dateien hängt nur von Takt und Figur ab, nicht vom Zufall der Logik.
#include <string>

#include "game/combat.h"
#include "game/game_session.h"

namespace silver::game {

namespace {

struct VoiceTable {
    const char* folder;  // Figurenordner (Anfang genügt: "sg" für sgrunt, sguard, sgboss)
    const char* hit;     // Vorsilbe, an die 1 bis hit_count angehängt wird
    int hit_count;
    const char* die;  // Vorsilbe für den Tod, leer = humandie
    int die_count;    // 0: Name ohne Ziffer
};

const VoiceTable kVoices[] = {
    {"david", "davehit", 5, "dvduh", 3},      {"grandad", "granhit", 4, "granuh", 3},
    {"sekune", "sekhit", 4, "sekdie", 0},     {"jug", "jughit", 4, "jugdies", 0},
    {"vivienne", "vivhit", 4, "humandie", 0}, {"chiaro", "chihit", 3, "humandie", 0},
    {"cagen", "caghit", 4, "humandie", 0},    {"sg", "sgrdhit", 3, "sgrddie", 2},
    {"slieuten", "sgrdhit", 3, "sgrddie", 2}, {"scaptain", "sgrdhit", 3, "sgrddie", 2},
    {"sarcher", "sgrdhit", 3, "sgrddie", 2},  {"imp", "imphit", 3, "impdie", 2},
    {"wingimp", "imphit", 3, "impdie", 2},    {"yelimp", "imphit", 3, "impdie", 2},
    {"golem", "golhit", 5, "goldead", 0},     {"liz", "lizhit", 2, "lizdie", 2},
    {"litl_liz", "lizhit", 2, "lizdie", 2},   {"skel", "skelhit", 3, "skeldie", 3},
    {"fastmonk", "monkhit", 3, "monkdie", 2}, {"medmonk", "monkhit", 3, "monkdie", 2},
    {"mystmonk", "monkhit", 3, "monkdie", 2}, {"ogre", "ogrehit", 3, "ogredie", 0},
    {"orc", "orchit", 3, "orcdie", 0},        {"cyclops", "cychit", 0, "cycdie", 0},
    {"flayer", "flayhit", 3, "flaydie", 2},   {"aflayer", "flayhit", 3, "flaydie", 2},
    {"eflayer", "flayhit", 3, "flaydie", 2},  {"iflayer", "flayhit", 3, "flaydie", 2},
    {"lflayer", "flayhit", 3, "flaydie", 2},  {"iwarrior", "iwarhit", 3, "iwardie", 2},
    {"plguemen", "plaghit", 3, "plagdie", 2}, {"rend", "rendhit", 3, "renddie", 0},
    {"viking", "vikhit", 1, "vikded", 0},     {"gbee", "beehit", 0, "beedie", 0},
    {"behold", "behold", 3, "beholdie", 0},   {"apocalyp", "apoclgh", 0, "apocdie", 0},
};

const VoiceTable* voice_for(const Fighter& f) {
    if (!f.info) return nullptr;
    const std::string& n = f.info->name;
    for (const VoiceTable& v : kVoices) {
        const std::string p = v.folder;
        if (n == p || (p.size() <= 3 && n.compare(0, p.size(), p) == 0)) return &v;
    }
    return nullptr;
}

std::string numbered(const char* base, int count, int64_t pick) {
    if (count <= 0) return base;
    return std::string(base) + std::to_string(1 + int(pick % count));
}

}  // namespace

void CombatSystem::play(const std::string& name, const Actor& a) {
    s_->audio_sink().play_named(name, true, a.position);
}

void CombatSystem::sound_swing(const Fighter& f, const Actor& a) {
    const int64_t pick = s_->tick_ + a.handle / 16;
    if (f.weapon >= 0)
        play(numbered("swrdatt", 3, pick), a);
    else
        play("pwoosh1", a);
}

void CombatSystem::sound_hit(const Fighter& victim, const Actor& va) {
    const int64_t pick = s_->tick_ + va.handle / 16;
    play(numbered("swrdhit", 3, pick), va);
    if (const VoiceTable* v = voice_for(victim))
        play(numbered(v->hit, v->hit_count, pick / 3), va);
    else
        play("hitflesh", va);
}

void CombatSystem::sound_block(const Actor& va) {
    play(numbered("swrdblk", 4, s_->tick_), va);
}

void CombatSystem::sound_death(const Fighter& f, const Actor& a) {
    const VoiceTable* v = voice_for(f);
    if (v && v->die && v->die[0])
        play(numbered(v->die, v->die_count, s_->tick_), a);
    else
        play("humandie", a);
}

}  // namespace silver::game
