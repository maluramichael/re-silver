#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace silver::game {

class GameSession;

// Spielstände (docs/module-ablauf.md). Eigenes Binärformat, kein Nachbau des Originalformats (das ist unbekannt,
// die Original-Exe wird nicht untersucht). Ohne Fenster: der Kern schreibt Bytes, die Ablage liegt in SaveStore.
//
// Datei (little-endian):
//   "RSAV", u32 Formatversion, u32 Zahl der Abschnitte,
//   je Abschnitt: 4 Zeichen Kennung, u32 Länge, Inhalt
//     INFO  Name, Zeitpunkt, Raum, Takt
//     PREV  Vorschaubild u16 Breite, u16 Höhe, Breite x Höhe x 3 Byte RGB
//     SESS  Zustand der GameSession (save_session), mit eigener Versionsnummer
//     ITEM  Gegenstände (vorbereitet: noch leer, kommt mit Kreismenü und engine/gamedata)
//   u32 CRC-32 (Polynom 0xEDB88320, wie ZIP) über alles davor.
// Unbekannte Abschnitte werden übersprungen (spätere Zusätze bleiben lesbar), eine neuere Formatversion oder eine
// falsche Prüfsumme wird abgelehnt.
constexpr uint32_t kSaveVersion = 1;
// Version 2 (02.12.2026): Dialogzustand (Auslöser, Themen, Antwort, BREAK, Zähler).
// Version 3 (02.12.2026): Zustand der Gegenstände (ItemSink::save_state, game/items_state.h).
// Version 4 (02.12.2026): Magie (MagicSystem::write_state) und Actor::time_scale.
// Version 5 (02.12.2026): Kampf (CombatSystem::write_state) und die Kampffelder der Figuren (shield, shield_max,
// hold, dead, engaged). Ältere bleiben lesbar (Kämpfer werden dann aus den Figuren neu angelegt).
// Version 6 (02.12.2026): Handlung (game/story.h: Eingangstür, besuchte Räume, Karte, Türmerker, 193), Raumvariante
// des geladenen Raums, Raumgedächtnis als drei Ganzzahlen statt Lage. Ältere bleiben lesbar.
// Version 9 (06.12.2026): zurückgestellte Gefährten (51, 221) hinter der Handlung. Ältere bleiben lesbar.
// Version 10 (06.12.2026): je Eintrag, ob er im Rebellenlager wartet (game/camp.h). Ältere bleiben lesbar.
// Version 11 (06.12.2026): Truhen in verlassenen Räumen (game/char_history.h). Ältere bleiben lesbar.
// Version 12 (06.12.2026): Werte der Gefährten, die die Gruppe verlassen haben. Ältere bleiben lesbar.
// Version 13 (06.12.2026): Kamerafahrt (287, 288); Kampfzustand 2 (zweites Leben). Ältere bleiben lesbar.
// Version 14 (07.12.2026): je Raumanimation der Takt des letzten Bildwechsels (Zeichenreihenfolge). Ältere bleiben
// lesbar. Version 15 (07.12.2026): Befehlslisten in den Zuständen der Exe, Kampfzustand 5 (Modul 13 aus). Ältere
// lesbar. Version 16 (07.12.2026): Feuerdämon (Kampfzustand 6) und seine Geschosse (Magie 2). Ältere bleiben lesbar.
// Version 17 (07.12.2026): Zeitgeber 213/297. Version 18 (07.12.2026): Teleportfelder (153), Kampfzustand 7.
// Ältere bleiben lesbar. Version 19 (07.12.2026): Stand der Türregel (game/doors.cpp). Ältere bleiben lesbar.
// Version 20 (07.12.2026): wartende Gefährten (52 char_stay_behind). Ältere bleiben lesbar.
// Version 21 (07.12.2026): start_tick einer wartenden Raumanimation zählt mit. Ältere bleiben lesbar.
// Version 22 (07.12.2026): Weg ans Türschloss (Actor::pending_unlock). Ältere bleiben lesbar.
// Version 23 (22.12.2026): loot of the enemy generators (command 10). Older ones stay readable.
// Version 24 (29.12.2026): Actor::player, the guest who leads a hero (co-op). Older ones stay readable.
// Version 25 (30.12.2026): names given by function 265. Older ones stay readable.
// Version 26 (31.12.2026): the point a hero faces (Actor::face_point). Older ones stay readable.
constexpr uint32_t kSessionStateVersion = 26;  // 7: Befehlslisten der Figuren (game/char_script.h)

// Plätze: das Handbuch (S. 4) nennt keine Zahl, sagt aber "To scroll through the saved game slots, use the up and
// down cursor keys", also mehr Plätze als die Liste auf einmal zeigt. 20 ist eigene Wahl (offen).
constexpr int kSaveSlots = 20;
constexpr int kPreviewWidth = 160, kPreviewHeight = 120;
constexpr size_t kMaxSaveName = 32;  // Zeichen (Windows-1252 wie die Schriften)

struct SavePreview {
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;  // 0x00RRGGBB, zeilenweise von oben
    bool empty() const { return pixels.empty(); }
};

// Vorbereitet für Gegenstände (Kreismenü, Inventar): Besitzer (Figurkennung, 0 = Gruppe), Art, Anzahl, Ladung,
// Merker (ausgerüstet usw.). Heute immer leer.
struct SaveItem {
    int32_t owner = 0;
    int32_t type = 0;
    int32_t count = 0;
    int32_t charge = -1;
    uint32_t flags = 0;
};

struct SaveInfo {
    std::string name;                 // vom Spieler eingegeben
    int64_t saved_at = 0;             // Sekunden seit 1970 (std::time)
    std::string room;                 // "gebiet/raum"
    int64_t ticks = 0;                // Logiktakte seit Spielbeginn (Spielzeit = ticks / kTicksPerSecond)
    uint32_t version = kSaveVersion;  // beim Lesen: Formatversion der Datei
};

struct SaveGame {
    SaveInfo info;
    SavePreview preview;
    std::vector<uint8_t> session;  // save_session
    std::vector<SaveItem> items;
};

// Ganzer Zustand der Session als Bytes: Raum, Takt, Ausschnitt, Gruppe, alle Figuren mit Lage, Weg, Animation und
// Werten, Raumanimationen, Wegpunkte, Raumgedächtnis, Musik und Töne in Schleife, alle Spielvariablen (global,
// Objektfelder, Raumzustände aller Räume, Gebietsfelder), Datenvariablen des laufenden Raumskripts, Kennungen und
// Zufall der Skriptschnittstelle. Nicht dabei: Sichtfenster (Darstellung), Zähler der Skriptfunktionen.
// Gespeichert wird zwischen zwei Takten (Befehlsliste leer, kein Raumwechsel offen, kein angehaltener Skriptlauf).
std::vector<uint8_t> save_session(const GameSession& s);
// Stellt den Zustand wieder her. Liest erst alles und lädt den Raum, bevor die Session geändert wird: bei einem
// Fehler (Ausnahme mit Meldung) bleibt sie unverändert. Danach laufen Musik und Raumgeräusche wieder.
void load_session(GameSession& s, ByteView state);
// Kann jetzt gespeichert werden? (Raum geladen, kein angehaltener Skriptlauf)
bool can_save(const GameSession& s);

// Spielstand aus der laufenden Session (Name, Zeit jetzt, Raum, Takt, Zustand). Vorschaubild setzt der Aufrufer.
SaveGame capture_save(const GameSession& s, const std::string& name);

// Verkleinert ein Bild (32 Bit 0x00RRGGBB) durch Mitteln auf w x h.
SavePreview make_preview(const uint32_t* pixels, int width, int height, int w = kPreviewWidth, int h = kPreviewHeight);

std::vector<uint8_t> encode_save(const SaveGame& g);
// Wirft std::runtime_error (falsche Kennung, neuere Version, Prüfsumme, abgeschnitten). info_only: SESS und ITEM
// nicht übernehmen (Liste der Spielstände).
SaveGame decode_save(ByteView file, bool info_only = false);

uint32_t crc32(ByteView data, uint32_t crc = 0);

// Eine Spielstandsdatei an beliebigem Ort (Plätze von SaveStore, Schnappschüsse game/snapshots.h). Schreiben legt den
// Ordner an (eine Ebene), schreibt erst eine Zwischendatei und ersetzt dann: ein Absturz zerstört den alten Stand
// nicht. Lesen wirft wie decode_save.
void write_save_file(const std::string& path, const SaveGame& g);
SaveGame read_save_file(const std::string& path);

// "02.12.2026 14:05" in Ortszeit.
std::string format_save_time(int64_t saved_at);
// "1:02:03" aus Takten.
std::string format_play_time(int64_t ticks);

// Ablage der Spielstände: ein Ordner mit save01.sav bis saveNN.sav. Vorgabe <exe>/saves (docs/module-ablauf.md:
// XP kennt kein Benutzerverzeichnis für Spiele, das Spiel läuft aus seinem eigenen Ordner, silver.ini liegt
// daneben; ein Ordner ist leicht zu sichern und zu löschen).
class SaveStore {
public:
    struct Entry {
        bool used = false;
        bool broken = false;  // Datei da, aber nicht lesbar (Meldung in error)
        std::string error;
        SaveInfo info;
        SavePreview preview;
    };

    explicit SaveStore(std::string dir, int slots = kSaveSlots);
    static std::string default_dir();

    const std::string& dir() const { return dir_; }
    int slots() const { return slots_; }
    std::string path(int slot) const;
    bool exists(int slot) const;

    Entry entry(int slot) const;
    std::vector<Entry> list() const;
    void write(int slot, const SaveGame& g);  // write_save_file
    SaveGame read(int slot) const;
    bool remove(int slot);

private:
    void check_slot(int slot) const;
    std::string dir_;
    int slots_;
};

// Speichern durch den Spieler (Seite "Speichern"): zählt saved_games_count, daran sieht das Skript des Chronisten, dass
// gespeichert wurde, und lässt ihn verschwinden. Die Exe zählt nach dem Schreiben (0x500df0); hier vor der Aufnahme,
// damit er auch im geladenen Stand geht. Schlägt das Schreiben fehl, wirft es, und der Zähler bleibt.
SaveGame save_to_slot(GameSession& s, SaveStore& store, int slot, const std::string& name, const SavePreview& preview);

}  // namespace silver::game
