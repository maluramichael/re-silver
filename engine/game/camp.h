#pragma once
#include <cstdint>
#include <vector>

namespace silver::game {

class GameSession;

// Abgewählte Gefährten gehen ins Rebellenlager und warten dort an ihrem Platz aus valid_hero_list_p (Handbuch S. 15,
// belegt an der Exe 0x4a0950, 0x4cdc30, 0x4cbc90; docs/module-dialoge.md). Wer wartet, steht als Raumgedächtnis des
// Lagers im Spielstand (Kennung minus Figurnummer, wie das Original die Figur in den Raum des Lagers speichert).
class Camp {
public:
    static constexpr const char* kRoom = "haven/h_camptp";

    explicit Camp(GameSession& s) : s_(s) {}
    void clear() { leaving_.clear(); }
    // Gefährtenwahl bestätigt: die Gewählten verlassen das Lager, die Abgewählten warten auf 258.
    void chosen(const std::vector<int32_t>& selected, const std::vector<int32_t>& deselected);
    // 258: die Abgewählten gehen, door -1 an ihren Platz im Lager, sonst durch diesen Ausgang dorthin.
    void send(int door);
    // Nach dem Betreten des Lagers: die Wartenden an ihre Plätze stellen, wenn das Raumskript sie nicht schon anlegt.
    void populate();

private:
    GameSession& s_;
    std::vector<int32_t> leaving_;  // abgewählt, noch nicht losgeschickt
};

}  // namespace silver::game
