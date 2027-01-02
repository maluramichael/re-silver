#pragma once
#include <memory>
#include <string>
#include <vector>

#include "platform/os.h"
#include "re/perf.h"
#include "re/window_types.h"
#ifdef _WIN32
#include "re/win32/present_d3d9.h"
#include "re/win32/window.h"
#else
#include "platform/keys_sdl.h"
#include "re/sdl/window.h"
#endif

namespace silver {

class Surface;
using WindowMode = re::WindowMode;

bool background_mode();
void show_error_box(const char* title, const char* text);

class Window {
public:
    Window(const std::string& title, int client_width, int client_height, const RECT* tile = nullptr);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    bool pump_messages();
    void present(const Surface& surface);
    void set_overlay(re::perf::Display* overlay);
    static int fitting_scale(int src_w, int src_h);
    void set_mode(WindowMode mode);
    void set_content_size(int width, int height);
    void set_exclusive_size(int width, int height);
    WindowMode mode() const;
    void set_fullscreen_kind(WindowMode mode);
    bool take_mode_changed();
    void set_presentation(bool integer, bool blur_borders);
    void set_output(bool direct3d, bool smooth);
    std::string output_info() const;
    bool read_presented(Surface& out);
    void set_mouse_confined(bool want);
    void set_cursor_hidden(bool hidden);
    RECT planned_rect() const;
    DWORD planned_style() const;
    int exclusive_width() const;
    int exclusive_height() const;
    bool clip_rect(RECT& rect) const;
    HWND handle() const;
    int width() const;
    int height() const;
    bool key_down(int virtual_key) const;
    int mouse_x() const;
    int mouse_y() const;
    void mouse_in(int src_w, int src_h, int& x, int& y) const;
    void set_mouse_in(int src_w, int src_h, int x, int y);
    bool mouse_left() const;
    bool mouse_right() const;
    bool mouse_seen() const;
    void set_escape_closes(bool on);

private:
    bool integer_ = true;
    bool closed_ = false;
    bool tiled_ = false;
    bool escape_closes_ = true;
    int content_w_ = 640;
    int content_h_ = 480;
    re::Rect tile_ = {};
#ifdef _WIN32
    bool present_direct3d(const Surface& surface);
    void resize_background_client();

    std::unique_ptr<re::win32::Window> window_;
    std::unique_ptr<re::win32::D3d9Presenter> d3d9_;
    re::win32::D3d9PresentOptions d3d9_options_ = {false, true, false, false};
    std::vector<uint32_t> overlay_pixels_;
    bool want_d3d9_ = false;
    bool presented_d3d9_ = false;
    bool key_events_[256] = {};
    bool left_event_ = false;
    bool right_event_ = false;
    bool want_clip_ = false;
    bool armed_ = false;
    bool active_ = false;
    bool injected_mouse_ = false;
    bool injected_seen_ = false;
    int injected_x_ = 0;
    int injected_y_ = 0;
    int want_exclusive_w_ = 0;
    int want_exclusive_h_ = 0;
    re::perf::Display* overlay_ = nullptr;
#else
    std::unique_ptr<re::sdl::Window> window_;
    HeldKeys held_;
#endif
};

}  // namespace silver
