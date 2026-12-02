#pragma once
#include <cstdint>

namespace silver::game {

class GameSession;

// Schmale Schnittstelle für Schaden und Heilung an Figuren, für Magie (engine/game/magic.h), Skripte und alles, was
// nicht selbst ein Nahkampfhieb ist. Die Rechnung (Trefferchance, Waffe, Zauberstärke, Rüstung) macht der Aufrufer
// mit engine/gamedata/rules.h; hier wird nur der fertige Betrag gebucht. Deterministisch, ohne Zufall.
//
// Ein Weg für Leben und Tod (docs/module-kampf.md): mit CombatSystem (Regelfall) gehen Schaden und Heilung durch
// CombatSystem::take_damage/heal. Lebenspunkte stehen in Actor::hp/hp_max (gespiegelt im Objektfeld
// character_stats_p + 28 für die Skripte), ein Zaubertreffer zählt wie ein Hieb (Merker "getroffen",
// Trefferzähler, der Getroffene wird aufmerksam), bei 0 stirbt die Figur über CombatSystem::kill (Gegner:
// Todesanimation, Liegezeit, verlassen den Raum; Helden: nächster Held wird primär, alle tot: party_dead).

enum class DamageKind : uint8_t { Melee, Ranged, Magic, Script };

struct DamageInfo {
    int32_t source = 0;      // Kennung der Figur, die trifft (0 = keine, etwa ein Raumeffekt)
    int amount = 0;          // Punkte, schon nach Rüstung und Schild
    uint32_t element = 0;    // Bitmaske wie Gegenstandswort 4: 1 Feuer, 2 Eis, 4 Leben, 8 Blitz, 16 Erde, 32 Säure,
                             // 64 Zeit, 128 Licht (docs/module-spieldaten.md)
    DamageKind kind = DamageKind::Magic;
};

struct DamageResult {
    bool valid = false;      // Ziel gefunden und noch nicht besiegt
    int dealt = 0;           // abgezogene Punkte
    bool killed = false;     // Lebenspunkte jetzt 0
};

// Zieht amount von den Lebenspunkten ab (nicht unter 0). Figuren ohne Werte (hp_max 0, etwa unsichtbare Gegner)
// bekommen beim ersten Treffer 1 Lebenspunkt zugeschrieben, damit sie besiegbar sind (eigene Regel).
DamageResult apply_damage(GameSession& s, int32_t target, const DamageInfo& d);

// Heilt bis höchstens hp_max. Rückgabe: geheilte Punkte. Besiegte Figuren werden nicht geheilt.
int apply_heal(GameSession& s, int32_t target, int amount);

// Ist die Figur besiegt (hp 0 nach einem Treffer, Todesanimation läuft oder ist vorbei)?
bool is_defeated(const GameSession& s, int32_t target);

}  // namespace silver::game
