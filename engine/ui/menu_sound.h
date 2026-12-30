#pragma once

namespace silver::ui {

// Sounds of the ring menu and the inventory, number in sound set 0 (sound/sfxdefs.sct), proven in the exe (calls of
// 0x502cb0).
enum class MenuSound : int {
    None = 0,
    Open = 0x60,
    Back = 0x61,
    Move = 0x62,
    Used = 0x63,
    Hero = 0x65,
    Refused = 0x66
};

}  // namespace silver::ui
