#pragma once
// Welche Datei zu welcher Tonnummer, Musik und Sprache gehört.
//
// Tonnummern: Die Raumskripte laden mit Funktion 189 (load_sound_set) einen Tonsatz und spielen mit Funktion 162
// (play_loaded_sound: Tonnummer, Modus, Satz, Ort) einen Ton daraus (Namen der Funktionen aus silver-sct
// docs/catalog/functions.md, nur gelesen). Die Sätze stehen nicht in der Exe, sondern im Skript
// sound/sfxdefs.sct: Skript 0 setzt Spielvariablen auf Felder im Datenabschnitt (eigener Befund am Skript, die
// Aufteilung in Sätze zeigt silver-sct docs/catalog/sound.md, die Tabelle hier wird aber aus der Datei gelesen,
// nichts davon ist abgeschrieben). Aufbau (belegt, tests/test_audio.cpp):
//
//   Satzliste    Datenwörter mit Zeigern auf Sätze, 0 am Ende; Index = Satznummer (0 bis 84)
//   Satz         Zeiger auf Einträge, 0 am Ende; Tonnummer n ist Eintrag n - 1 (vermutet, siehe unten)
//   Eintrag      Gruppen zu 6 Wörtern, -1 am Ende:
//                  Bild, Zeiger auf den Namen, 0, Lautstärke?, Art?, 100
//                oder -7, -n statt -1 (n = Zahl der Gruppen, vermutet: wiederholen); beginnt der Eintrag mit -3, n, 0, 0, 0, 0, folgen n Gruppen, von denen eine zufällig gewählt
//                wird (vermutet nach dem Aufbau); sonst spielen alle Gruppen, jede bei ihrem Bild (Satz 0:
//                Schritte "thud" bei Bild 35 und 44 einer Animation, vermutet).
//
// Musik: Funktion 200 (play_bgm) nennt einen Namen, die Datei ist sound/<name>.wav (belegt: alle Namen in allen
// Skripten finden ihre Datei). Sprache: der Name einer Antwort im Dialog (ENG) ohne vorangestellte '?', '+', '$'
// ist die WAV im Raumordner (belegt für 2.031 von 2.483 Antworten, der Rest ist Oberflächentext ohne Sprache).
#include <cstdint>
#include <string>
#include <vector>

namespace silver {

class GameData;
struct ScriptFile;

struct SoundVariant {
    std::string name;      // Dateiname ohne Endung, wie in der Datei geschrieben ("Dooropn2", "BLANK")
    int32_t frame = 0;     // Wort 0: Bild einer Animation (vermutet), in den Sätzen ab 1 fast immer 0; -2 offen
    int32_t field2 = 0;    // Wort 2: immer 0 (belegt)
    int32_t volume = 0;    // Wort 3: 10 bis 220 (vermutet Lautstärke)
    int32_t mode = 0;      // Wort 4: 0, 1, 2, 4 (offen)
    int32_t field5 = 0;    // Wort 5: immer 100 (belegt; vermutet Tonhöhe oder Lautstärke in Prozent)
};

struct SoundEntry {
    bool random = false;  // Kopf -3: eine Gruppe zufällig
    std::vector<SoundVariant> variants;
    int32_t repeat = 0;   // Ende -7, -n statt -1: n (gleich der Gruppenzahl), vermutet Wiederholung
};

struct SoundSet {
    std::vector<SoundEntry> entries;
};

// Ersetzung eines Eintrags aus Satz 0 (Bewegungsgeräusche der Figuren) durch einen eigenen.
struct SoundOverride {
    int32_t event = 0;  // Index in Satz 0 (belegt: immer kleiner als general_events)
    SoundEntry entry;
};

struct SoundTable {
    std::vector<SoundSet> sets;                         // Index = Satznummer aus load_sound_set
    // Zweite Liste (Spielvariable override_sound_event_list in silver-sct): je Eintrag Paare aus Ereignis und
    // Ton, 0 am Ende. Vermutet: eine Liste je Figur, die ihre eigenen Schritte, Treffer und Tode bringt; welche
    // Figur welche Liste nimmt, ist offen.
    std::vector<std::vector<SoundOverride>> overrides;
    int32_t general_events = 0;                         // Zahlwert (max_general_char_sound_events in silver-sct)
    uint32_t set_list_var = 0;            // Nummern der Spielvariablen, auf die Skript 0 die Listen legt
    uint32_t override_list_var = 0;
    uint32_t general_events_var = 0;

    // Eintrag zur Tonnummer (ab 1) eines Satzes, nullptr außerhalb.
    const SoundEntry* entry(int32_t set, int32_t number) const;
};

// Liest die Tabelle aus einem gelesenen sfxdefs.sct. Wirft std::runtime_error, wenn der Aufbau nicht passt.
SoundTable parse_sound_table(const ScriptFile& sfxdefs);
// Liest <spiel>/silver/sound/sfxdefs.sct.
SoundTable load_sound_table(const GameData& data);

// Pfade relativ zu <spiel>/silver, klein geschrieben, mit '/'.
std::string sound_file(const std::string& name);                            // "sound/<name>.wav"
std::string music_file(const std::string& bgm_name);                        // "sound/<name>.wav"
// Zweiter Teil eines Musikstücks: endet der Name auf 1, derselbe Name mit 2 ("rainpt1" → "sound/rainpt2.wav"),
// sonst leer. Ob die Datei da ist, prüft der Aufrufer. Vermutet (docs/module-ton.md): die Skripte nennen nur den
// ersten Teil, der zweite ist lang und trägt teils eine Schleife im smpl-Block.
std::string music_loop_file(const std::string& bgm_name);
std::string speech_file(const std::string& room, const std::string& reply);  // "levels/<room>/<name>.wav"

}  // namespace silver
