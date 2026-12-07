#pragma once
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "core/bytes.h"
#include "core/vec3.h"

namespace silver {
class GameData;
}

namespace silver::game {

class GameSession;

// Handlung (Meilenstein 8, docs/module-handlung.md): Raumwechsel aus Skripten, Weltkarte, Filme aus Skripten,
// Spielende. Gehört zur Logik (ohne Fenster, deterministisch); die Darstellung erfährt über MovieSink (game/sinks.h)
// von Filmen und vom Ende und meldet mit GameSession::finish_movie() zurück. Nummern und Deutung der
// Skriptfunktionen aus docs/funktionen.tsv; die Umsetzung der Funktionen steht in game/story_api.cpp.

// Ort der Weltkarte aus levels/map.sct (Skript 0 legt die Tabelle an: 9 Wörter je Ort, Ende -1; belegt im Test
// function_survey und story_map): Gebiet, Raum, Wort 2 (0 bis 3, gedeutet als Ausgang, an dem die Gruppe ankommt,
// vermutet; Test story_map: alle 29 sind Ausgänge mit Türsatz im Raum), Name (Schlüssel in global.eng), x, y im
// Kartenbild levels/jarrah.raw.
struct MapPlace {
    std::string room;      // "gebiet/raum"
    std::string name_key;  // "REB_CAMP"
    int entry = 0;
    int x = 0, y = 0;
};
std::vector<MapPlace> load_map_places(const GameData& data);

// Klickfläche (Art) unter dem Hintergrundpixel bg_x, bg_y, -1 keine. Wie exit_at (game/input.h) mit 4 Pixeln Rand.
int zone_at(const GameSession& s, int bg_x, int bg_y);

// Raumwechsel, den ein Skript (230, 193), die Karte oder das Entwicklerwerkzeug anstößt. Ausgeführt am Ende des
// Takts (Skript) oder sofort zwischen zwei Takten (Karte, Werkzeug).
struct SceneChange {
    std::string room;         // "gebiet/raum"
    bool has_pos = false;     // 230: feste Lage (x, y, z aus dem Datenabschnitt des Skripts)
    Vec3 pos;
    int arrival = -1;         // Ankunft wie durch diesen Ausgang des Zielraums (Türsatz B nach C), -1 keine
    int entry_door = -1;      // Rückgabe von get_entry_door (111) im Zielraum; -1 = Ankunft ohne Tür
    bool set_state = false;   // 230: room_state des Zielraums setzen (nach on_exit des alten Raums, vermutet)
    int32_t state = 0;
    std::string why;          // für das Protokoll
};

class Story {
public:
    explicit Story(GameSession& s);

    void reset();

    // ---- Vom Kern ----
    // Raum betreten: Eingangstür merken (111), Raum als besucht zählen (Karte).
    void entered(const std::string& room, int entry_door);
    // Logik steht (Film läuft oder Spiel zu Ende): GameSession::tick tut nichts.
    bool waiting() const { return !movie_.empty() || ended_; }
    // Held hat einen Ausgang erreicht: hat 193 ihn in einen anderen Raum geschickt? Dann liegt der Wechsel bereit.
    bool exit_redirected(int32_t actor);
    bool has_change() const { return has_change_; }
    SceneChange take_change();
    // Führt einen Raumwechsel aus (leave, Zielzustand, Variante, Lage). Wirft wie load_room.
    void perform(const SceneChange& c);

    // ---- Skriptfunktionen ----
    int32_t entry_door() const { return entry_door_; }                       // 111
    void change_scene(const SceneChange& c);                                 // 230
    void send_char(int32_t actor, const std::string& room, int32_t arrival);  // 193
    void set_door_flags(const std::string& room, int exit, int32_t flags);   // 113
    int32_t door_flags(const std::string& room, int exit) const;
    void play_movie(const std::string& rel);                                 // 203, 204
    void end_game();                                                         // 38
    void show_map();                                                         // 11
    void open_save_screen() { save_request_ = true; }                        // 302
    // Gefährten außerhalb der Gruppe, eine Liste wie die Figurengeschichte der Exe (0x4cc9e0, 0x4cbc90). camp 0 =
    // zurückgestellt (51 vor remove_char, palace/s_throne; 221 holt sie wieder, outro/e_throne; 68 vergisst sie),
    // sonst Figurnummer: wartet im Rebellenlager (game/camp.h). Gemerkt wird die Kennung (Werte und Gegenstände:
    // docs/module-handlung.md).
    void keep_char(const std::string& id, int32_t camp = 0) { away_.push_back({id, camp}); }
    std::vector<std::string> take_kept_chars();  // nur die zurückgestellten
    void leave_camp(int32_t camp);
    bool in_camp(int32_t camp) const;

    // Klick auf eine Klickfläche des Raums (game/room.h RoomZone): Spielvariable global_zone_type = Art (das Skript
    // setzt sie nach dem Auswerten selbst auf 0, gno/teleroom). Aufruf zwischen zwei Takten aus der Ansicht.
    void click_zone(int type);

    // ---- Filme ----
    const std::string& movie() const { return movie_; }
    void finish_movie();
    bool ended() const { return ended_; }

    // ---- Weltkarte (Handbuch S. 12: mit der Karte reist man zwischen besuchten Orten) ----
    const std::vector<MapPlace>& map_places() const;
    bool map_available() const { return map_; }
    void give_map() { map_ = true; }
    bool visited(const std::string& room) const { return visited_.count(room) != 0; }
    std::vector<bool> visited_places() const;
    // Reise zu Ort i der Karte: nur mit Karte, zu besuchten Orten, nicht im Dialog und nicht in Zwischensequenzen
    // (Eingabesystem 2). Wechselt sofort den Raum. false, wenn die Reise nicht geht (Grund im Protokoll).
    bool travel(int place);
    // Ansicht: 11 hat die Karte geöffnet (einmal abholen).
    bool take_map_request();
    // Ansicht: 302 will die Seite "Speichern" (Chronist, einmal abholen). Ohne Ansicht passiert nichts, das Skript
    // sieht dann "nicht gespeichert".
    bool take_save_request() { return std::exchange(save_request_, false); }

    // ---- Spielstand (game/savegame.cpp, Version 6) und Determinismus ----
    void write_state(std::vector<uint8_t>& out) const;
    // Liest den Zustand; apply = false prüft nur (wirft bei Fehlern, ändert nichts).
    void read_state(ByteView in, bool apply);
    uint64_t hash() const;

private:
    GameSession& s_;
    int32_t entry_door_ = -1;
    std::set<std::string> visited_;
    bool map_ = false;
    bool map_request_ = false;
    bool save_request_ = false;
    std::string movie_;
    bool ended_ = false;
    std::map<std::pair<std::string, int>, int32_t> door_flags_;
    // 193 an einen Helden, der gerade durch einen Ausgang geht: nach dem Ausgang in diesen Raum.
    int32_t redirect_actor_ = 0;
    struct Away {
        std::string id;
        int32_t camp;
    };
    std::vector<Away> away_;
    SceneChange redirect_;
    bool has_change_ = false;
    SceneChange change_;
    mutable std::vector<MapPlace> places_;
    mutable bool places_loaded_ = false;
};

}  // namespace silver::game
