#pragma once
#include <cstdint>

namespace silver::game {

class GameSession;

// What a running scene makes of the mouse pointer.
enum class ScenePointer : uint8_t {
    Free,    // no scene: the pointer follows what lies under it
    Watch,   // the open book: the player can only watch and listen
    Choose,  // the arrow: a line with yes/no, companions or trade wants a click
    Hidden,  // end sequence
};

// As in silver.exe 0x4997d0: a forced camera move comes first, then the input system (0x499a20 for 2, 0x49996c for 4).
ScenePointer scene_pointer(const GameSession& g);

}  // namespace silver::game
