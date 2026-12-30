#include "platform/presenter_win32.h"

#include "gfx/surface.h"
#include "gfx/viewport.h"
#include "platform/present_d3d9_win32.h"
#include "platform/present_gdi_win32.h"
#include "re/background.h"

namespace silver {

Presenter::Presenter() = default;

Presenter::~Presenter() {
    close();
}

void Presenter::close() {
    d3d_.reset();  // before its window
    if (probe_) DestroyWindow(probe_);
    probe_ = nullptr;
}

void Presenter::set_output(bool direct3d, bool smooth) {
    smooth_ = smooth;
    if (want_d3d_ == direct3d) return;
    want_d3d_ = direct3d;
    d3d_tried_ = false;
    d3d_note_.clear();
    d3d_.reset();
}

std::string Presenter::output_info() const {
    if (d3d_) return "Direct3D 9, " + d3d_->adapter();
    return d3d_note_.empty() ? "GDI" : "GDI (" + d3d_note_ + ")";
}

bool Presenter::read_presented(Surface& out) {
    return d3d_ && presented_ && d3d_->read_back(out);
}

// Target for Direct3D: in background mode the game window is minimised, so a window of its own outside all screens
// that is never shown and gets neither the focus nor an entry in the taskbar.
HWND Presenter::output_window(HWND window, const SIZE& client, bool background) {
    if (!background) return window;
    if (!probe_)
        probe_ = CreateWindowExA(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, "STATIC", "", WS_POPUP, re::kBackgroundPos,
                                 re::kBackgroundPos, client.cx, client.cy, nullptr, nullptr, GetModuleHandleA(nullptr),
                                 nullptr);
    return probe_;
}

// true: Direct3D is in charge (also when nothing arrived just now), false: GDI draws.
bool Presenter::present_direct3d(HWND window, const SIZE& client, const Surface& s, bool integer,
                                 const re::perf::Image* overlay, bool background) {
    presented_ = false;
    if (want_d3d_ && !d3d_tried_) {
        d3d_tried_ = true;
        d3d_ = D3d9Presenter::create(output_window(window, client, background), d3d_note_);
    }
    if (!d3d_) return false;
    const ViewRect r = fit_view(s.width(), s.height(), client.cx, client.cy, integer);
    d3d_->set_overlay(overlay);
    presented_ = d3d_->present(s, r, client, smooth_);
    if (presented_ || !d3d_->failed()) return true;  // screen locked, device lost: next picture
    d3d_note_ = "Direct3D 9: " + d3d_->error();
    d3d_.reset();
    return false;
}

void Presenter::present(HWND window, const SIZE& client, const Surface& s, bool integer, bool blur,
                        const re::perf::Image* overlay, bool background) {
    if (present_direct3d(window, client, s, integer, overlay, background) || IsIconic(window)) return;
    HDC dc = GetDC(window);
    present_surface(dc, client.cx, client.cy, s, integer, blur, backdrop_, overlay);
    ReleaseDC(window, dc);
}

}  // namespace silver
