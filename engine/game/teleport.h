#pragma once
#include <string>
#include <vector>

#include "world/exits.h"

namespace silver {
class GameData;
}

namespace silver::game {

class GameSession;
class ItemSystem;

// Teleporter for testers (tab "Teleporter" of the F10 menu, docs/testing.md; re-playbook chapter 37).

struct TeleportArea {
    std::string name;                // folder below silver/levels ("gno")
    std::vector<std::string> rooms;  // folders below it ("boilarea")
};

// Every room that has a room archive: per area of levels/levels.sct the rooms in the order of the table, then the
// folders the table does not name.
std::vector<TeleportArea> teleport_areas(const GameData& data, const LevelTable& levels);

// What the party has after the jump.
enum class Gear : int { Carried = 0, NewGame = 1, Everything = 2 };

// Gear::Everything: each item of the game once for the first hero, full gold and ammunition, all orbs at level 3.
void give_everything(GameSession& session, ItemSystem& items);

}  // namespace silver::game
