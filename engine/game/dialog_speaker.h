#pragma once
#include <string>

#include "ui/speaker_box.h"

namespace silver::game {

class GameSession;
struct Actor;

// The figure in the room behind the speaker of a line ("MAYOR", "VILLAGER2"), nullptr if there is none. Name and digit
// have to match (silver.exe 0x49e410, no digit counts as 0).
const Actor* find_speaker(const GameSession& g, const std::string& speaker);

// Where that figure stands in the 640x480 window of the interface. False if it is not in the room or behind the camera.
bool speaker_anchor(const GameSession& g, const std::string& speaker, ui::SpeakerAnchor& out);

}  // namespace silver::game
