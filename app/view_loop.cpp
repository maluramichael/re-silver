#include "view_loop.h"

#include "platform/clock.h"
#include "platform/os.h"

#include <algorithm>
#include <cstdlib>

#include "core/log.h"
#include "gfx/surface.h"
#include "platform/window.h"

namespace silver {

bool parse_view_shot(const std::string& a, const std::function<std::string()>& next, ViewShot& o) {
    if (a == "-scale")
        o.scale = std::max(1, std::atoi(next().c_str()));
    else if (a == "-quit")
        o.quit_after = std::atof(next().c_str());
    else if (a == "-shot")
        o.shot = next();
    else if (a == "-shot-at")
        o.shot_at = std::atof(next().c_str());
    else
        return false;
    return true;
}

bool finish_view_frame(Window& win, const Surface& screen, double t, ViewShot& o, bool allow_shot) {
    win.present(screen);
    if (allow_shot && !o.shot.empty() && !o.shot_done && t >= o.shot_at) {
        screen.save_bmp(o.shot);
        log_line("Bild gespeichert: %s", o.shot.c_str());
        o.shot_done = true;
    }
    if (o.quit_after > 0 && t >= o.quit_after) return false;
    sleep_ms(15);
    return true;
}

}  // namespace silver
