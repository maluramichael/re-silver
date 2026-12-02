#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>

namespace silver {
class GameData;
}

namespace silver::game {

// VORLÄUFIG: Zuordnung Figur -> Modell und Bewegungsanimationen, bis engine/gamedata (eigener Baustein, Werte aus
// charstat.sct, chartemp.sct, gen_anim.sct) sie liefert. Austauschbar: der Spielkern ruft nur resolve_animations()
// bzw. CharacterLibrary::get(). Heuristik und Belege in docs/module-spiel.md, kurz:
//   - Modell: Kennung aus create_char ("nimp", "NJANITOR", "nrebel1", "htyronis.", "HDAVID") ohne Vorsilbe
//     h/n/f/b/i (Bedeutung nach silver-sct docs/catalog/characters.md: h spielbar, n neutral, f Feind), ohne
//     angehängte Zeichen . ! * und Ziffern, ergibt den Ordner chars/<name>/ mit <name>.chr (183 Kennungen in den
//     Skripten, 168 so gefunden; Erhebung mit Python über silver-sct out/*.tsct, nicht im Test).
//   - Bewegung: Ereignis 0 Stehen, 2 Gehen, 8 Laufen aus der allgemeinen Tabelle in chars/anims/gen_anim.sct
//     (Skript 0 legt sie in general_movement_anims_table_p; Einträge zu 5 Wörtern, erstes Wort Name: UStand,
//     Fast180, Walk, ..., Run; im Test gelesen), ersetzt durch die Figurentabelle aus chars/<name>/<name>.sct
//     (Skript 1 setzt override_movement_anims_table; Einträge zu 6 Wörtern: Name, Ereignis, ...; imp: Ereignis 0 =
//     impish). Animationsdatei: erst im Ordner der Figur, dann chars/anims.
//   - Werte: HP und MAGIC aus Skript 0 der Figurendatei (Spielvariablen character_stats_p + 28 und + 32).
//   - Geschwindigkeit: Fortbewegung von Knoten 0 je Bild in der Geh- bzw. Laufanimation (walk.anm 228 Einheiten in
//     30 Bildern, docs/module-figuren.md); ein Bild = ein Logiktakt (docs/module-spiel.md).
struct AnimationSet {
    bool provisional = true;   // immer true, solange die Heuristik gilt
    std::string id;            // Kennung wie im Skript
    std::string folder;        // chars/<folder>/, leer wenn nicht gefunden
    std::string model;         // Pfad unter silver/, leer = unsichtbar (Gegenstände, unbekannte Figuren)
    std::string stand, walk, run;  // Pfade unter silver/, leer wenn nicht gefunden
    uint32_t stand_frames = 1, walk_frames = 1, run_frames = 1;  // letzte Bildnummer + 1
    float walk_speed = 7.6f;   // Raumeinheiten je Takt
    float run_speed = 15.0f;
    int32_t hp = 0, mp = 0;    // aus dem Figurenskript, 0 wenn keins
    std::map<int, std::string> overrides;  // Ereignis -> Animationsname (Figurenskript)
};

// Kopfdaten einer ANM/AN2 für die Logik (ohne Spuren).
struct AnimInfo {
    std::string path;
    uint32_t frames = 1;       // letzte Bildnummer + 1
    bool loop = false;
    float root_motion = 0;     // waagrechte Strecke von Knoten 0 je Bild (0 ohne Lagespur)
};

// Lädt und merkt sich Figuren, Animationsköpfe und die allgemeine Tabelle. Ohne Fenster, deterministisch.
class CharacterLibrary {
public:
    explicit CharacterLibrary(const GameData& data);
    ~CharacterLibrary();

    const AnimationSet& get(const std::string& character_id);
    // Animation nach Namen ("pfew", "stdstill"): erst chars/<folder>/, dann chars/anims/. nullptr, wenn keine.
    const AnimInfo* anim(const std::string& folder, const std::string& name);
    // Ordner einer Kennung (Heuristik oben), leer wenn keiner.
    std::string folder_for(const std::string& character_id) const;
    // Allgemeine Bewegungstabelle aus gen_anim.sct: Ereignis -> Name.
    const std::map<int, std::string>& general_table();

private:
    AnimationSet resolve(const std::string& id);
    const GameData& data_;
    std::set<std::string> chr_files_;  // "chars/imp/imp.chr", klein
    std::map<std::string, std::unique_ptr<AnimationSet>> sets_;
    std::map<std::string, std::unique_ptr<AnimInfo>> anims_;  // Schlüssel: Pfad; nullptr = fehlt
    bool general_loaded_ = false;
    std::map<int, std::string> general_;
};

// Austauschbare Einzelfunktion (vorläufig, siehe oben).
AnimationSet resolve_animations(const GameData& data, const std::string& character_id);

std::string lower_ascii(std::string s);

}  // namespace silver::game
