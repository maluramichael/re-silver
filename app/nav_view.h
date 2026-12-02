#pragma once
#include <string>

namespace silver {

class GameData;

// Ansicht für Laufen und Raumwechsel (Meilenstein 2/4, docs/module-navigation.md):
//   silver.exe -room gebiet/raum -nav [-nav-path x,y] [-nav-exit n] [-scroll x,y]
// Zeigt den Hintergrund, die Böden (grün, je zusammenhängendem Gebiet eine Tönung), Übergänge (hellblau), Stufen
// (orange), Randkanten (rot), Ausgänge (Türfläche violett, Laufziel weiß, Türsatzpunkte A rot, B blau, C grün)
// und den Weg (gelb) vom Startpunkt (Ankunft durch Ausgang 0, sonst ein Boden) zum Klickpunkt.
// Maus: links Weg zum Klickpunkt (auf einer Türfläche: Weg zum Ausgang), rechts neuen Startpunkt setzen.
// Enter: Raumwechsel durch den zuletzt angeklickten Ausgang. Pfeile scrollen, Tab blendet die Laufdaten aus/ein.
// -nav-path x,y klickt beim Start auf den Bildschirmpunkt (Bildbelege), -nav-exit n wechselt beim Start durch
// Ausgang n und zeigt die Ankunft im Zielraum.
struct NavViewOptions {
    std::string room;
    bool click = false;
    int click_x = 0, click_y = 0;
    int exit = -1;
    int scroll_x = 0, scroll_y = 0;
    int scale = 1;
    double quit_after = 0;
    std::string shot;
    double shot_at = 1;
};

int run_nav_view(const GameData& data, const NavViewOptions& opt);

}  // namespace silver
