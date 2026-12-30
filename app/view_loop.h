#pragma once
#include <functional>
#include <string>

namespace silver {

class Surface;
class Window;

// Options and end of a frame shared by the developer viewers.
struct ViewShot {
    std::string shot;       // -shot: bitmap to write, empty for none
    double shot_at = 1;     // -shot-at: seconds after the start
    double quit_after = 0;  // -quit: seconds, 0 runs until the window closes
    int scale = 1;          // -scale: window size
    bool shot_done = false;
};

// True when `a` was -scale, -quit, -shot or -shot-at; its value is read with `next` and stored.
bool parse_view_shot(const std::string& a, const std::function<std::string()>& next, ViewShot& o);

// Presents the frame, writes the screenshot once when it is due and waits for the next frame.
// False when the loop has to end. `allow_shot` false skips the screenshot (a viewer that takes its own).
bool finish_view_frame(Window& win, const Surface& screen, double t, ViewShot& o, bool allow_shot = true);

}  // namespace silver
