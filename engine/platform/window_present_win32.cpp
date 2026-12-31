#include "platform/window.h"

#include <algorithm>

#include "gfx/surface.h"

namespace silver {
namespace {

// Anvil draws the overlay at the client origin. Leave the pixels around the panel transparent.
void place_panel(const re::perf::Image& panel, int width, int height, std::vector<uint32_t>& pixels) {
    pixels.assign(static_cast<size_t>(width) * height, 0);
    for (int y = std::max(0, panel.y); y < height; ++y) {
        const uint32_t* row = panel.pixels + ((y - panel.y) / panel.scale) * panel.width;
        uint32_t* out = pixels.data() + static_cast<size_t>(y) * width;
        for (int x = std::max(0, panel.x); x < width; ++x) out[x] = row[(x - panel.x) / panel.scale];
    }
}

}  // namespace

void Window::resize_background_client() {
    const HWND hwnd = handle();
    if (!window_->background() || tiled_ || MonitorFromWindow(hwnd, MONITOR_DEFAULTTONULL)) return;
    const re::Rect planned = window_->planned_rect();
    int w = planned.right - planned.left, h = planned.bottom - planned.top;
    // Anvil records the mode off-screen. Its D3D9 presenter still sizes the back buffer to the actual client area.
    if (mode() != WindowMode::Windowed) {
        RECT outer = {};
        GetWindowRect(hwnd, &outer);
        w += outer.right - outer.left - window_->width();
        h += outer.bottom - outer.top - window_->height();
    }
    SetWindowPos(hwnd, nullptr, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

bool Window::present_direct3d(const Surface& surface) {
    presented_d3d9_ = false;
    if (!want_d3d9_) return false;
    if (!d3d9_) d3d9_ = std::make_unique<re::win32::D3d9Presenter>(handle(), d3d9_options_);
    if (!d3d9_->ok()) return false;

    const int w = window_->width(), h = window_->height();
    const re::perf::Image* panel = overlay_ ? overlay_->image(w, h) : nullptr;
    const int right = panel ? std::min(w, panel->x + panel->width * panel->scale) : 0;
    const int bottom = panel ? std::min(h, panel->y + panel->height * panel->scale) : 0;
    if (right > 0 && bottom > 0) {
        place_panel(*panel, right, bottom, overlay_pixels_);
        presented_d3d9_ =
            d3d9_->present(surface.pixels(), surface.width(), surface.height(), overlay_pixels_.data(), right, bottom);
    } else {
        presented_d3d9_ = d3d9_->present(surface.pixels(), surface.width(), surface.height());
    }
    return d3d9_->ok();  // A lost device still owns presentation while it recovers.
}

bool Window::read_presented(Surface& out) {
    if (!presented_d3d9_ || !d3d9_) return false;
    std::vector<uint32_t> pixels;
    int w = 0, h = 0;
    if (!d3d9_->read_back(&pixels, &w, &h)) return false;
    out = Surface(w, h);
    std::copy(pixels.begin(), pixels.end(), out.pixels());
    return true;
}

}  // namespace silver
