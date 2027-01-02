#include "platform/window.h"

#include <algorithm>

#include "gfx/surface.h"
#include "gfx/viewport.h"
#include "re/background.h"
#ifdef _WIN32
#include "platform/quiet.h"
#else
#include <SDL.h>
#endif

namespace silver {

bool background_mode() {
    return re::background_mode("SILVER_BACKGROUND");
}

void show_error_box(const char* title, const char* text) {
    if (background_mode()) return;
#ifdef _WIN32
    wchar_t wide_text[1024] = {}, wide_title[128] = {};
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide_text, 1023) &&
        MultiByteToWideChar(CP_UTF8, 0, title, -1, wide_title, 127))
        quiet::message(nullptr, wide_text, wide_title, MB_ICONERROR);
    else
        quiet::message(nullptr, text, title, MB_ICONERROR);
#else
    re::sdl::show_error_box(title, text);
#endif
}

Window::Window(const std::string& title, int client_width, int client_height, const RECT* tile) {
    re::WindowOptions options;
    options.background_env = "SILVER_BACKGROUND";
    options.events = true;
    if (tile) {
        tile_.left = tile->left;
        tile_.top = tile->top;
        tile_.right = tile->right;
        tile_.bottom = tile->bottom;
        options.tile = &tile_;
        if (background_mode()) {
            options.background_env = nullptr;
            options.visible = false;
        }
    }
#ifdef _WIN32
    options.oversize = background_mode() && !tile;
    window_ = std::make_unique<re::win32::Window>(title, client_width, client_height, options);
    window_->set_event_hook([this](const void* raw) {
        const MSG& msg = *static_cast<const MSG*>(raw);
        if (msg.message == WM_ACTIVATE)
            active_ = LOWORD(msg.wParam) != WA_INACTIVE;
        else if (msg.message == WM_ACTIVATEAPP)
            active_ = msg.wParam != 0;
        else if (msg.message == WM_KILLFOCUS || msg.message == WM_ENTERSIZEMOVE ||
                 (msg.message == WM_SIZE && msg.wParam == SIZE_MINIMIZED)) {
            armed_ = false;
        } else if (msg.message == WM_LBUTTONDOWN || msg.message == WM_RBUTTONDOWN) {
            armed_ = !tiled_;
        }
        return false;
    });
#else
    window_ = std::make_unique<re::sdl::Window>(title, client_width, client_height, options);
    window_->set_event_hook([this](const void* event) {
        held_.handle(event);
        return false;  // the window sees it too
    });
#endif
    tiled_ = tile != nullptr;
    window_->set_escape_closes(false);
}

Window::~Window() = default;

bool Window::pump_messages() {
    if (closed_) return false;
#ifdef _WIN32
    std::fill(std::begin(key_events_), std::end(key_events_), false);
    left_event_ = false;
    right_event_ = false;
#endif
    const bool alive = window_->pump_messages();
    const std::vector<re::WindowEvent> events = window_->take_events();
    for (const re::WindowEvent& event : events) {
        if (event.type == re::WindowEvent::Type::KeyDown && event.key == VK_ESCAPE && escape_closes_) closed_ = true;
#ifdef _WIN32
        if (event.type == re::WindowEvent::Type::KeyDown) key_events_[event.key & 0xff] = true;
        if (event.type == re::WindowEvent::Type::ButtonDown && event.key == re::kVkLButton) left_event_ = true;
        if (event.type == re::WindowEvent::Type::ButtonDown && event.key == re::kVkRButton) right_event_ = true;
        if (event.type == re::WindowEvent::Type::MouseMove) injected_mouse_ = false;
#endif
    }
    closed_ = closed_ || !alive;
    return !closed_;
}

void Window::present(const Surface& surface) {
    content_w_ = surface.width();
    content_h_ = surface.height();
    window_->set_content_size(surface.width(), surface.height());
#ifdef _WIN32
    if (present_direct3d(surface)) return;
#endif
    window_->present(surface.pixels(), surface.width(), surface.height());
}

void Window::set_overlay(re::perf::Display* overlay) {
#ifdef _WIN32
    overlay_ = overlay;
#endif
    window_->set_overlay(overlay);
}

int Window::fitting_scale(int src_w, int src_h) {
#ifdef _WIN32
    return re::win32::Window::fitting_scale(src_w, src_h, "SILVER_BACKGROUND");
#else
    return re::sdl::Window::fitting_scale(src_w, src_h, "SILVER_BACKGROUND");
#endif
}

void Window::set_mode(WindowMode mode) {
    window_->set_mode(mode);
#ifdef _WIN32
    armed_ = mode != WindowMode::Windowed && !tiled_;
    resize_background_client();
#endif
}
void Window::set_content_size(int width, int height) {
    content_w_ = width;
    content_h_ = height;
    window_->set_content_size(width, height);
}

void Window::set_exclusive_size(int width, int height) {
#ifdef _WIN32
    want_exclusive_w_ = width;
    want_exclusive_h_ = height;
    window_->set_exclusive_size(width, height);
#else
    (void)width;
    (void)height;
#endif
}

WindowMode Window::mode() const {
    return window_->mode();
}
void Window::set_fullscreen_kind(WindowMode mode) {
    window_->set_fullscreen_kind(mode);
}
bool Window::take_mode_changed() {
    const bool changed = window_->take_mode_changed();
#ifdef _WIN32
    if (changed) resize_background_client();
#endif
    return changed;
}

void Window::set_presentation(bool integer, bool blur_borders) {
    integer_ = integer;
#ifdef _WIN32
    d3d9_options_.integer_scale = integer;
    if (d3d9_) d3d9_->set_options(d3d9_options_);
#endif
    window_->set_presentation(integer, blur_borders);
}

void Window::set_output(bool direct3d, bool smooth) {
#ifdef _WIN32
    if (want_d3d9_ != direct3d) {
        want_d3d9_ = direct3d;
        d3d9_.reset();
        presented_d3d9_ = false;
    }
    d3d9_options_.smooth = smooth;
    if (d3d9_) d3d9_->set_options(d3d9_options_);
#else
    (void)direct3d;
    (void)smooth;
#endif
}

std::string Window::output_info() const {
#ifdef _WIN32
    if (d3d9_ && d3d9_->ok()) return "Direct3D 9";
    return want_d3d9_ ? "GDI (Direct3D 9 unavailable)" : "GDI";
#else
    return "SDL";
#endif
}

#ifndef _WIN32
bool Window::read_presented(Surface& out) {
    (void)out;
    return false;
}
#endif

void Window::set_mouse_confined(bool want) {
#ifdef _WIN32
    want_clip_ = want && !tiled_;
#endif
    window_->set_mouse_confined(want);
}
void Window::set_cursor_hidden(bool hidden) {
    window_->set_cursor_hidden(hidden);
}
RECT Window::planned_rect() const {
    const re::Rect rect = window_->planned_rect();
    return {rect.left, rect.top, rect.right, rect.bottom};
}
DWORD Window::planned_style() const {
    return mode() == WindowMode::Windowed ? WS_OVERLAPPEDWINDOW : WS_POPUP;
}
int Window::exclusive_width() const {
#ifdef _WIN32
    if (background_mode() && mode() == WindowMode::Exclusive) {
        if (content_w_ <= 0 || content_h_ <= 0) return 0;
        const auto modes = re::win32::Window::display_modes(reinterpret_cast<HWND__*>(window_->native_handle()));
        if (want_exclusive_w_ > 0 && std::any_of(modes.begin(), modes.end(), [this](const re::DisplayMode& mode) {
                return mode.width == want_exclusive_w_ && mode.height == want_exclusive_h_;
            }))
            return want_exclusive_w_;
        int chosen = 0;
        for (const re::DisplayMode& mode : modes)
            if (mode.height > 0 && mode.width <= width() && mode.height <= height() && mode.width % content_w_ == 0 &&
                mode.height == mode.width / content_w_ * content_h_)
                chosen = (std::max)(chosen, mode.width);
        return chosen;
    }
#endif
    return window_->exclusive_width();
}
int Window::exclusive_height() const {
#ifdef _WIN32
    const int width = exclusive_width();
    return width > 0 && content_w_ > 0 ? (want_exclusive_h_ > 0 ? want_exclusive_h_ : width / content_w_ * content_h_)
                                       : 0;
#else
    return window_->exclusive_height();
#endif
}

bool Window::clip_rect(RECT& rect) const {
#ifdef _WIN32
    if (background_mode()) {
        if (!want_clip_ || !armed_ || !active_ || tiled_) {
            rect = {};
            return false;
        }
        const re::ViewRect view = fit_view(content_w_, content_h_, width(), height(), integer_);
        const RECT area = {std::max(0, view.x), std::max(0, view.y), std::min(width(), view.x + view.w),
                           std::min(height(), view.y + view.h)};
        const RECT outer = planned_rect();
        RECT frame = {0, 0, 0, 0};
        AdjustWindowRect(&frame, planned_style(), FALSE);
        const int x = outer.left - frame.left;
        const int y = outer.top - frame.top;
        rect = {area.left + x, area.top + y, area.right + x, area.bottom + y};
        return true;
    }
    re::Rect clipped;
    const bool active = window_->clip_rect(clipped);
    if (active) {
        const re::ViewRect view = fit_view(content_w_, content_h_, width(), height(), integer_);
        const RECT area = {std::max(0, view.x), std::max(0, view.y), std::min(width(), view.x + view.w),
                           std::min(height(), view.y + view.h)};
        POINT origin = {0, 0};
        if (background_mode()) {
            const RECT outer = planned_rect();
            RECT frame = {0, 0, 0, 0};
            AdjustWindowRect(&frame, planned_style(), FALSE);
            origin = {outer.left - frame.left, outer.top - frame.top};
        } else {
            ClientToScreen(handle(), &origin);
        }
        rect = {area.left + origin.x, area.top + origin.y, area.right + origin.x, area.bottom + origin.y};
    } else {
        rect = {};
    }
    return active;
#else
    return window_->clip_rect(rect);
#endif
}
HWND Window::handle() const {
    return reinterpret_cast<HWND>(window_->native_handle());
}
int Window::width() const {
    if (background_mode() && mode() != WindowMode::Windowed) {
        const re::Rect rect = window_->planned_rect();
        return rect.right - rect.left;
    }
    return window_->width();
}
int Window::height() const {
    if (background_mode() && mode() != WindowMode::Windowed) {
        const re::Rect rect = window_->planned_rect();
        return rect.bottom - rect.top;
    }
    return window_->height();
}
bool Window::key_down(int key) const {
#ifdef _WIN32
    return window_->key_down(key) || key_events_[key & 0xff];
#else
    return held_.down(key);
#endif
}
int Window::mouse_x() const {
#ifdef _WIN32
    return injected_mouse_ ? injected_x_ : window_->mouse_x();
#else
    return window_->mouse_x();
#endif
}
int Window::mouse_y() const {
#ifdef _WIN32
    return injected_mouse_ ? injected_y_ : window_->mouse_y();
#else
    return window_->mouse_y();
#endif
}
void Window::mouse_in(int src_w, int src_h, int& x, int& y) const {
    window_to_image(fit_view(src_w, src_h, width(), height(), integer_), src_w, src_h, mouse_x(), mouse_y(), x, y);
}

void Window::set_mouse_in(int src_w, int src_h, int x, int y) {
#ifdef _WIN32
    image_to_window(fit_view(src_w, src_h, width(), height(), integer_), src_w, src_h, x, y, injected_x_, injected_y_);
    injected_mouse_ = true;
    injected_seen_ = true;
    if (!background_mode() && GetForegroundWindow() == handle()) {
        POINT point = {injected_x_, injected_y_};
        if (ClientToScreen(handle(), &point)) SetCursorPos(point.x, point.y);
    }
#else
    int px = 0, py = 0;
    image_to_window(fit_view(src_w, src_h, width(), height(), integer_), src_w, src_h, x, y, px, py);
    SDL_Window* native = static_cast<SDL_Window*>(window_->native_handle());
    int points_w = 0, points_h = 0;
    SDL_GetWindowSize(native, &points_w, &points_h);
    if (points_w > 0 && width() > 0) px = int(int64_t(px) * points_w / width());
    if (points_h > 0 && height() > 0) py = int(int64_t(py) * points_h / height());
    if (!background_mode() && SDL_GetKeyboardFocus() == native) SDL_WarpMouseInWindow(native, px, py);
    SDL_Event event = {};
    event.type = SDL_MOUSEMOTION;
    event.motion.windowID = SDL_GetWindowID(native);
    event.motion.x = points_w > 0 && width() > 0 ? px * width() / points_w : px;
    event.motion.y = points_h > 0 && height() > 0 ? py * height() / points_h : py;
    SDL_PushEvent(&event);
#endif
}

bool Window::mouse_left() const {
#ifdef _WIN32
    return window_->mouse_left() || left_event_;
#else
    return window_->mouse_left();
#endif
}
bool Window::mouse_right() const {
#ifdef _WIN32
    return window_->mouse_right() || right_event_;
#else
    return window_->mouse_right();
#endif
}
bool Window::mouse_seen() const {
#ifdef _WIN32
    return injected_seen_ || window_->mouse_seen();
#else
    return window_->mouse_seen();
#endif
}
void Window::set_escape_closes(bool on) {
    escape_closes_ = on;
}

}  // namespace silver
