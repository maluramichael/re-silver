// Animationstabellen: Aktionen der Plätze in chars/anims/gen_anim.sct, Auflösung der Namen zu Dateien.
// Belege und Begründungen: docs/module-spieldaten.md, Abschnitt Animationen.
#include <cctype>

#include "assets/game_data.h"
#include "core/file.h"
#include "gamedata/game_database.h"

namespace silver {

const char* evidence_label(Evidence e) {
    switch (e) {
        case Evidence::Proven:
            return "belegt";
        case Evidence::Assumed:
            return "vermutet";
        case Evidence::OwnRule:
            return "eigene Regel";
        case Evidence::Open:
            return "offen";
    }
    return "?";
}

const char* anim_action_name(AnimAction a) {
    static const char* const kNames[] = {
        "-",
        "stehen",
        "gehen",
        "losgehen",
        "laufen",
        "loslaufen",
        "drehen links 90",
        "drehen rechts 90",
        "drehen links 180",
        "drehen rechts 180",
        "warten",
        "kampfstand",
        "rutschen",
        "schritt",
        "ausweichen zurück",
        "ausweichen rechts",
        "ausweichen links",
        "parieren",
        "treffer",
        "treffer hinten",
        "treffer links",
        "treffer rechts",
        "treffer oben",
        "niedergeschlagen",
        "benommen",
        "stromschlag",
        "bewusstlos",
        "aufstehen",
        "tod",
        "waffe ziehen",
        "waffe wegstecken",
        "trinken",
        "essen",
        "werfen",
        "schild nehmen",
        "schild ablegen",
        "schild hoch",
        "schild halten",
        "schild runter",
        "bogen nehmen",
        "bogen ablegen",
        "bogen zielen",
        "bogen schießen",
        "fernzauber",
        "flächenzauber",
        "magie zielen",
        "beschwören",
        "erscheinen",
        "reden",
        "ja",
        "nein",
        "geste",
        "springen",
        "fallen",
        "landen",
        "ducken",
        "schneller hieb",
        "hieb mit drehung",
        "ausfall",
        "hieb von oben",
        "rückhand",
        "schwung links",
        "schwung rechts",
        "hieb nach oben",
        "spezialangriff",
    };
    static_assert(sizeof(kNames) / sizeof(kNames[0]) == size_t(AnimAction::Count), "Namen der Aktionen");
    return size_t(a) < size_t(AnimAction::Count) ? kNames[size_t(a)] : "?";
}

// Plätze 0 bis 164 der Bewegungstabelle. Die Namen auf den Plätzen sind belegt (gen_anim.sct, im Test), die
// Aktion ist nach dem Namen und nach den Überschreibungen der Figurenskripte vermutet: Beth setzt "stdstill" auf
// Platz 0 und "bethwalk" auf Platz 2, der Bär "dogbob" auf 0, "dogwalk" auf 2, "DOGRUN" auf 8, "Dogdead" auf 38,
// "dgtogrd"/"dggloop"/"dggup" auf 106 bis 108 (Schild hoch/halten/runter), "DOGHIT" auf 64 bis 67.
AnimAction move_slot_action(int slot) {
    using A = AnimAction;
    switch (slot) {
        case 0:
            return A::Stand;  // UStand
        case 2:
            return A::Walk;  // Walk
        case 3:
            return A::WalkStart;  // ToWalk
        case 8:
            return A::Run;  // Run
        case 9:
            return A::RunStart;  // ToRun
        case 12:
            return A::Skid;  // Skid
        case 13:
            return A::DodgeBack;  // DodgeB
        case 14:
            return A::DodgeRight;  // DodgeR
        case 15:
            return A::DodgeLeft;  // DodgeL
        case 16:
        case 17:
        case 18:
            return A::Parry;  // RParryF, RParryR, LParryL
        case 19:
            return A::Dazed;  // Dazed
        case 20:
            return A::HitAbove;  // HitAbove
        case 21:
        case 22:
            return A::Hit;  // HitFace
        case 23:
            return A::KnockDown;  // KnockDwn
        case 24:
            return A::GetUp;  // FlipUp
        case 25:
        case 26:
        case 29:
        case 30:
        case 37:
            return A::Step;  // StepK, StepF, FastHopB, FastHopF, PaceF
        case 33:
            return A::Duck;  // Duck
        case 34:
            return A::Jump;  // DropJump
        case 35:
            return A::Fall;  // DropFall
        case 36:
            return A::Land;  // DropLnd1
        case 38:
        case 85:
            return A::Death;  // DieTwist, DieBack
        case 39:
        case 86:
            return A::Equip;  // REquip, 2Equip
        case 40:
        case 87:
            return A::Sheathe;  // RSheathe, 2Sheathe
        case 41:
            return A::Drink;  // Drink
        case 42:
            return A::ShieldEquip;  // ShldQuip
        case 43:
            return A::ShieldDisarm;  // ShldDisa
        case 45:
            return A::BowEquip;  // BowEquip
        case 46:
            return A::BowDisarm;  // BowDisar
        case 47:
            return A::BowShoot;  // BowShoot
        case 48:
            return A::BowAim;  // BowAim
        case 53:
            return A::TurnLeft90;  // Stan90a (a = gegen den Uhrzeigersinn, vermutet)
        case 54:
            return A::TurnRight90;  // Stan90c
        case 55:
            return A::TurnLeft180;  // Stan180a
        case 56:
            return A::TurnRight180;  // Stan180c
        case 57:
        case 58:
        case 59:
            return A::Idle;  // Stand (David: confused, confused, LookOut)
        case 64:
            return A::Hit;  // HitFace
        case 65:
            return A::HitBack;  // HitBack
        case 66:
            return A::HitLeft;  // HitL
        case 67:
            return A::HitRight;  // HitR
        case 72:
        case 73:
            return A::Unconscious;  // unc_fall, unc_pant
        case 74:
            return A::GetUp;  // unc_up
        case 77:
            return A::MagicAim;  // magkaim
        case 82:
        case 101:
        case 102:
        case 103:
        case 104:
        case 159:
        case 160:
        case 161:
        case 162:
        case 163:
            return A::Talk;  // talkslow, talk15..talk15e
        case 83:
            return A::Electrocuted;  // electro
        case 84:
            return A::CombatStand;  // Stand (Gegner: tarabob, lizstand, angbob, apocbob, wolfbob)
        case 96:
            return A::CastRanged;  // fcast
        case 99:
            return A::Yes;  // yes
        case 100:
            return A::No;  // no
        case 68:
        case 97:
        case 98:
        case 105:
        case 114:
        case 115:
        case 149:
        case 150:
        case 151:
        case 152:
        case 153:
        case 154:
        case 155:
        case 156:
        case 157:
        case 158:
        case 164:
            return A::Gesture;  // LookOut, confused, gstqustn, startle, goaway, cough, madlaugh .. angry, ahem
        case 106:
            return A::ShieldUp;  // shldup
        case 107:
            return A::ShieldHold;  // shldhold
        case 108:
            return A::ShieldDown;  // shlddown
        case 111:
        case 141:
        case 142:
            return A::Conjure;  // conjure
        case 120:
        case 121:
        case 122:
            return A::Eat;  // eatl, eatr, eat
        case 127:
            return A::Throw;  // throw
        case 131:
            return A::CastArea;  // areablst
        case 140:
            return A::Birth;  // birth
        default:
            return A::None;
    }
}

// Plätze 0 bis 27 der Angriffsgruppen. Namen belegt, Aktion vermutet nach den Namen und dem Handbuch S. 6 und 7
// (schneller Hieb, Schwung links/rechts, Ausfall nach vorn, Rückhand nach hinten, Spezialangriff). Spezial: Platz
// 20 + i gehört zur Schriftrolle mit Bit 256 << i in Wort 4 (W_DEATH flash, REAPER fatal, CLEAVER cutter, SCYTHE
// dethspin, FALCON tumble, BERSERK Platz 25, HURRICAN 2hurrica, ARMAGEDD armaged; belegt als Zahlen, Paarung
// vermutet).
AnimAction attack_slot_action(int slot) {
    using A = AnimAction;
    if (slot == 0 || slot == 1) return A::AttackQuick;  // RChop, RChopPP, ULPunch, URPunch
    if (slot >= 6 && slot <= 9) return A::AttackTurn;   // rchp90a/c, rchp180a/c
    if (slot == 10) return A::AttackLunge;              // lstab, kiki, StabTwo
    if (slot == 12) return A::AttackOverhead;           // HeadChop
    if (slot == 14) return A::AttackBack;               // revslice
    if (slot == 16) return A::AttackSwipeLeft;          // rslc180a
    if (slot == 17) return A::AttackSwipeRight;         // rslc180c
    if (slot == 18) return A::AttackUp;                 // slashup
    if (slot >= 20 && slot <= 27) return A::Special;
    return A::None;
}

const AnimEntry* AnimationSet::find(AnimAction a) const {
    for (const std::vector<AnimEntry>* list : {&move, &attack, &script})
        for (const AnimEntry& e : *list)
            if (e.action == a && !e.file.empty()) return &e;
    return nullptr;
}

std::vector<const AnimEntry*> AnimationSet::all(AnimAction a) const {
    std::vector<const AnimEntry*> out;
    for (const std::vector<AnimEntry>* list : {&move, &attack, &script})
        for (const AnimEntry& e : *list)
            if (e.action == a) out.push_back(&e);
    return out;
}

std::string resolve_anim_file(const GameData& data, const std::string& folder, const std::string& name) {
    std::string n = name;
    for (char& c : n) c = char(std::tolower(static_cast<unsigned char>(c)));
    if (n.empty()) return std::string();
    const std::string candidates[] = {"chars/" + folder + "/" + n + ".anm", "chars/" + folder + "/" + n + ".an2",
                                      "chars/anims/" + n + ".anm"};
    for (const std::string& c : candidates)
        if (!folder.empty() || c.compare(0, 12, "chars/anims/") == 0)
            if (file_exists(data.path(c))) return c;
    return std::string();
}

}  // namespace silver
