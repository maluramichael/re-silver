#include "platform/window.h"

#include <windowsx.h>

#include <algorithm>
#include <cstring>
#include <stdexcept>

#include "gfx/surface.h"
#include "gfx/viewport.h"
#include "platform/present_d3d9_win32.h"
#include "platform/quiet.h"
#include "re/background.h"

namespace silver {
namespace {
const char kClassName[] = "SilverEngineWindow";

// Ab Vista streckt Windows Fenster von Programmen ohne DPI-Angabe als Bitmap (bei 150 % ein 640x480-Fenster auf
// 960x720, unscharf): ganzzahlige Vergrößerung wäre dann nicht mehr ganzzahlig. SetProcessDPIAware gibt es erst ab
// Vista, deshalb über GetProcAddress (auf XP fehlt die Funktion, dort gibt es auch kein Strecken). Wie re-sacredgold.
void enable_dpi_awareness_once() {
    static bool done = false;
    if (done) return;
    done = true;
    HMODULE user = GetModuleHandleA("user32.dll");
    if (!user) return;
    using Fn = BOOL(WINAPI*)();
    // NOLINTNEXTLINE(bugprone-casting-through-void): FARPROC auf die echte Signatur, direkt warnt MSVC.
    auto fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(user, "SetProcessDPIAware")));
    if (fn) fn();
}

RECT monitor_rect(HWND hwnd, bool work_area) {
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    if (mon && GetMonitorInfoA(mon, &mi)) return work_area ? mi.rcWork : mi.rcMonitor;
    RECT r = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    return r;
}

bool same_rect(const RECT& a, const RECT& b) {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}
}  // namespace

bool background_mode() {
    return re::background_mode("SILVER_BACKGROUND");
}

void show_error_box(const char* title, const char* text) {
    // Messages are UTF-8 source literals; MessageBoxA showed them as mojibake ("GrГ¶Гџenfeld" on a Russian Windows,
    // GitHub issue 2). Not valid UTF-8 (a path in the ANSI code page): show it as ANSI.
    wchar_t wtext[1024] = {}, wtitle[128] = {};
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wtext, 1023) &&
        MultiByteToWideChar(CP_UTF8, 0, title, -1, wtitle, 127))
        quiet::message(nullptr, wtext, wtitle, MB_ICONERROR);
    else
        quiet::message(nullptr, text, title, MB_ICONERROR);
}

Window::Window(const std::string& title, int client_width, int client_height, const RECT* tile) {
    enable_dpi_awareness_once();
    HINSTANCE inst = GetModuleHandleA(nullptr);
    WNDCLASSA wc = {};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &Window::window_proc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconA(inst, MAKEINTRESOURCEA(1));  // app/silver.rc, fehlt in silver_test (dann NULL)
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = kClassName;
    RegisterClassA(&wc);  // schlägt beim zweiten Fenster fehl, das ist in Ordnung

    const DWORD style = WS_OVERLAPPEDWINDOW;
    RECT rc = {0, 0, client_width, client_height};
    AdjustWindowRect(&rc, style, FALSE);
    tiled_ = tile != nullptr;
    const RECT outer = tile ? *tile : RECT{0, 0, rc.right - rc.left, rc.bottom - rc.top};
    // Hintergrundmodus: schon beim Anlegen außerhalb aller Bildschirme. "Minimiert" allein reicht nicht, weil Windows
    // das erste ShowWindow eines Prozesses durch die Startangabe des Aufrufers ersetzt: das Fenster blitzte auf.
    const bool away = !tile && background_mode();
    hwnd_ =
        CreateWindowA(kClassName, title.c_str(), style, tile ? outer.left : (away ? re::kBackgroundPos : CW_USEDEFAULT),
                      tile ? outer.top : (away ? re::kBackgroundPos : CW_USEDEFAULT), outer.right - outer.left,
                      outer.bottom - outer.top, nullptr, nullptr, inst, this);
    if (!hwnd_) throw std::runtime_error("Fenster ließ sich nicht anlegen");
    width_ = client_width;
    height_ = client_height;
    src_w_ = client_width, src_h_ = client_height;
    if (tiled_) {
        RECT cr;
        if (GetClientRect(hwnd_, &cr)) width_ = cr.right, height_ = cr.bottom;
        planned_rect_ = outer;
        // SetWindowPos statt ShowWindow: das erste ShowWindow eines Prozesses ersetzt Windows durch die Startangabe
        // des Aufrufers, und die nähme den Fokus (re-playbook Abschnitt 18).
        if (!background_mode())
            SetWindowPos(hwnd_, HWND_TOP, outer.left, outer.top, outer.right - outer.left, outer.bottom - outer.top,
                         SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else if (background_mode()) {
        // Minimiert und ohne Fokus (der Rechner wird nebenher benutzt). present zeichnet dann nicht, -shot liest das
        // Surface.
        quiet::show(hwnd_, SW_SHOWMINNOACTIVE);
        planned_rect_ = outer;  // gedachte Lage auf dem Bildschirm, Ausgang für die vorgemerkten Wechsel
    } else {
        quiet::show(hwnd_, SW_SHOW);
    }
    UpdateWindow(hwnd_);
}

Window::~Window() {
    d3d_.reset();  // vor dem Fenster
    release_mouse();
    restore_display();
    if (probe_) DestroyWindow(probe_);
    if (hwnd_) DestroyWindow(hwnd_);
}

int Window::fitting_scale(int src_w, int src_h) {
    enable_dpi_awareness_once();
    RECT work = {};
    if (!SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0) || src_w <= 0 || src_h <= 0) return 1;
    for (int k = 8; k > 1; --k) {
        RECT rc = {0, 0, src_w * k, src_h * k};
        AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
        if (rc.right - rc.left <= work.right - work.left && rc.bottom - rc.top <= work.bottom - work.top) return k;
    }
    return 1;
}

bool Window::pump_messages() {
    MSG msg;
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) closed_ = true;
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return !closed_;
}

void Window::set_output(bool direct3d, bool smooth) {
    smooth_ = smooth;
    if (want_d3d_ == direct3d) return;
    want_d3d_ = direct3d;
    d3d_tried_ = false;
    d3d_note_.clear();
    d3d_.reset();
}

std::string Window::output_info() const {
    if (d3d_) return "Direct3D 9, " + d3d_->adapter();
    return d3d_note_.empty() ? "GDI" : "GDI (" + d3d_note_ + ")";
}

bool Window::read_presented(Surface& out) {
    return d3d_ && presented_ && d3d_->read_back(out);
}

// Direct3D-Ziel: im Hintergrundmodus ist das Spielfenster minimiert, dann ein eigenes Fenster außerhalb aller
// Bildschirme, das nie gezeigt wird und weder Fokus noch Eintrag in der Taskleiste bekommt.
HWND Window::output_window() {
    if (!background_mode()) return hwnd_;
    if (!probe_)
        probe_ =
            CreateWindowExA(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, "STATIC", "", WS_POPUP, re::kBackgroundPos,
                            re::kBackgroundPos, width_, height_, nullptr, nullptr, GetModuleHandleA(nullptr), nullptr);
    return probe_;
}

// true: Direct3D ist zuständig (auch wenn gerade nichts ankam), false: GDI zeichnet.
bool Window::present_direct3d(const Surface& s, const re::perf::Image* overlay) {
    presented_ = false;
    if (want_d3d_ && !d3d_tried_) {
        d3d_tried_ = true;
        d3d_ = D3d9Presenter::create(output_window(), d3d_note_);
    }
    if (!d3d_) return false;
    const ViewRect r = fit_view(s.width(), s.height(), width_, height_, integer_);
    presented_ = d3d_->present(s, r, SIZE{width_, height_}, smooth_, overlay);
    if (presented_ || !d3d_->failed()) return true;  // Bildschirm gesperrt, Gerät verloren: nächstes Bild
    d3d_note_ = "Direct3D 9: " + d3d_->error();
    d3d_.reset();
    return false;
}

void Window::present(const Surface& s) {
    // Minimiert zeigt nur Direct3D im Hintergrundmodus etwas (ins verborgene Fenster, Tests und Bildbelege).
    if (IsIconic(hwnd_) && !(want_d3d_ && background_mode())) return;
    src_w_ = s.width(), src_h_ = s.height();
    const re::perf::Image* overlay = overlay_ ? overlay_->image(width_, height_) : nullptr;
    if (present_direct3d(s, overlay) || IsIconic(hwnd_)) return;
    HDC dc = GetDC(hwnd_);
    present_surface(dc, width_, height_, s, integer_, blur_, backdrop_, overlay);
    ReleaseDC(hwnd_, dc);
}

namespace {

// The panel of the performance display, composed off screen (the picture under it, then the panel) and copied in one
// go: the window never shows the place without the panel, so it does not flicker.
void present_panel(HDC dc, int dst_w, int dst_h, const Surface& s, bool integer, bool blur,
                   std::vector<uint32_t>& scratch, const re::perf::Image& panel) {
    const int w = panel.width * panel.scale, h = panel.height * panel.scale;
    BITMAPINFO bi = {};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    void* bits = nullptr;
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (mem && bmp) {
        HGDIOBJ old = SelectObject(mem, bmp);
        SetViewportOrgEx(mem, -panel.x, -panel.y, nullptr);
        present_surface(mem, dst_w, dst_h, s, integer, blur, scratch);
        GdiFlush();
        re::perf::Image at_origin = panel;
        at_origin.x = at_origin.y = 0;
        re::perf::blend(at_origin, static_cast<uint32_t*>(bits), w, h, w);
        SetViewportOrgEx(mem, 0, 0, nullptr);
        BitBlt(dc, panel.x, panel.y, w, h, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
    }
    if (bmp) DeleteObject(bmp);
    if (mem) DeleteDC(mem);
}

}  // namespace

void present_surface(HDC dc, int dst_w, int dst_h, const Surface& s, bool integer, bool blur,
                     std::vector<uint32_t>& scratch, const re::perf::Image* overlay) {
    if (overlay) {
        present_panel(dc, dst_w, dst_h, s, integer, blur, scratch, *overlay);
        SaveDC(dc);
        ExcludeClipRect(dc, overlay->x, overlay->y, overlay->x + overlay->width * overlay->scale,
                        overlay->y + overlay->height * overlay->scale);
    }
    const ViewRect r = fit_view(s.width(), s.height(), dst_w, dst_h, integer);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(dc, COLORONCOLOR);
    if (r.x > 0 || r.y > 0 || r.x + r.w < dst_w || r.y + r.h < dst_h) {
        // Ränder ohne Flackern: das Bildrechteck ausgespart, dann die Ränder, dann das Bild.
        SaveDC(dc);
        ExcludeClipRect(dc, r.x, r.y, r.x + r.w, r.y + r.h);
        if (blur) {
            // Randbild in einem Viertel der Auflösung gerechnet und gestreckt: unscharf ist es ohnehin.
            const int bw = (dst_w + 3) / 4, bh = (dst_h + 3) / 4;
            make_backdrop(s.pixels(), s.width(), s.height(), bw, bh, scratch);
            bi.bmiHeader.biWidth = bw;
            bi.bmiHeader.biHeight = -bh;  // oben nach unten
            StretchDIBits(dc, 0, 0, dst_w, dst_h, 0, 0, bw, bh, scratch.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
        } else {
            RECT all = {0, 0, dst_w, dst_h};
            FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        }
        RestoreDC(dc, -1);
    }
    bi.bmiHeader.biWidth = s.width();
    bi.bmiHeader.biHeight = -s.height();
    StretchDIBits(dc, r.x, r.y, r.w, r.h, 0, 0, s.width(), s.height(), s.pixels(), &bi, DIB_RGB_COLORS, SRCCOPY);
    if (overlay) RestoreDC(dc, -1);
}

void Window::mouse_in(int src_w, int src_h, int& x, int& y) const {
    window_to_image(fit_view(src_w, src_h, width_, height_, integer_), src_w, src_h, mouse_x_, mouse_y_, x, y);
}

void Window::set_mouse_in(int src_w, int src_h, int x, int y) {
    image_to_window(fit_view(src_w, src_h, width_, height_, integer_), src_w, src_h, x, y, mouse_x_, mouse_y_);
    mouse_seen_ = true;
    if (background_mode() || GetForegroundWindow() != hwnd_) return;  // never take the pointer from another program
    POINT p = {mouse_x_, mouse_y_};
    if (ClientToScreen(hwnd_, &p)) SetCursorPos(p.x, p.y);
}

// ---- Anzeige ----

void Window::place(DWORD style, int x, int y, int w, int h) {
    planned_style_ = style;
    planned_rect_ = {x, y, x + w, y + h};
    if (background_mode()) {
        // Nur vormerken (Test): kein Popup über den Bildschirm. Client-Größe aus dem Rahmen des Stils.
        RECT fr = {0, 0, 0, 0};
        AdjustWindowRect(&fr, style, FALSE);
        width_ = w - (fr.right - fr.left), height_ = h - (fr.bottom - fr.top);
        return;
    }
    switching_ = true;
    if (IsWindowVisible(hwnd_)) style |= WS_VISIBLE;
    SetWindowLongA(hwnd_, GWL_STYLE, LONG(style));
    SetWindowPos(hwnd_, HWND_TOP, x, y, w, h, SWP_FRAMECHANGED | SWP_NOACTIVATE);
    RECT cr;
    if (GetClientRect(hwnd_, &cr) && cr.right > 0 && cr.bottom > 0) width_ = cr.right, height_ = cr.bottom;
    switching_ = false;
}

void Window::set_mode(WindowMode m) {
    // Hintergrundmodus: alles wird nur durchgespielt und vorgemerkt (planned_rect, exclusive_width, clip_rect),
    // das Fenster bleibt minimiert, der Bildschirmmodus unverändert (nur CDS_TEST). So prüft silver_test die Logik.
    const bool dry = background_mode();
    if (m == mode_) return;
    release_mouse();
    if (IsIconic(hwnd_) && !dry) quiet::show(hwnd_, SW_RESTORE);
    if (mode_ == WindowMode::Windowed) {
        if (dry)
            windowed_rect_ = planned_rect_;
        else
            GetWindowRect(hwnd_, &windowed_rect_);
    }
    restore_display();
    mode_ = m;
    armed_ = m != WindowMode::Windowed;
    if (m == WindowMode::Windowed) {
        const RECT& w = windowed_rect_;
        place(WS_OVERLAPPEDWINDOW, w.left, w.top, w.right - w.left, w.bottom - w.top);
    } else if (m == WindowMode::Borderless) {
        const RECT mr = monitor_rect(hwnd_, false);
        place(WS_POPUP, mr.left, mr.top, mr.right - mr.left, mr.bottom - mr.top);
    } else {
        enter_exclusive();
    }
}

void Window::enter_exclusive() {
    // Bildschirmmodus mit genau k-facher Bildgröße (1280x960 für 640x480), größtes k bis zur Desktopgröße. Wie das
    // Original, das im Vollbild den Modus wechselt (640x480), nur ganzzahlig größer. Kennt die Grafikkarte keinen
    // solchen Modus, bleibt es randlos in Desktopgröße (eigene Wahl, docs/module-anzeige.md).
    const RECT mr = monitor_rect(hwnd_, false);
    const int dw = mr.right - mr.left, dh = mr.bottom - mr.top;
    const int sw = src_w_ > 0 ? src_w_ : 640, sh = src_h_ > 0 ? src_h_ : 480;
    const bool dry = background_mode();
    exclusive_w_ = exclusive_h_ = 0;
    const auto try_mode = [&](int w, int h) {
        DEVMODEA dm = {};
        dm.dmSize = sizeof(dm);
        dm.dmPelsWidth = DWORD(w);
        dm.dmPelsHeight = DWORD(h);
        dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
        if (ChangeDisplaySettingsExA(nullptr, &dm, nullptr, dry ? CDS_TEST : CDS_FULLSCREEN, nullptr) ==
            DISP_CHANGE_SUCCESSFUL)
            exclusive_w_ = w, exclusive_h_ = h;
    };
    if (want_w_ > 0 && want_h_ > 0) try_mode(want_w_, want_h_);
    for (int k = (dw / sw < dh / sh ? dw / sw : dh / sh); k >= 1 && !exclusive_w_; --k) try_mode(sw * k, sh * k);
    display_changed_ = exclusive_w_ > 0 && !dry;
    if (dry && exclusive_w_) {
        place(WS_POPUP, mr.left, mr.top, exclusive_w_, exclusive_h_);  // so groß wäre der Bildschirm danach
        return;
    }
    const RECT nr = monitor_rect(hwnd_, false);
    place(WS_POPUP, nr.left, nr.top, nr.right - nr.left, nr.bottom - nr.top);
}

void Window::restore_display() {
    if (!display_changed_) return;
    ChangeDisplaySettingsA(nullptr, 0);
    display_changed_ = false;
}

bool Window::take_mode_changed() {
    const bool r = mode_changed_;
    mode_changed_ = false;
    return r;
}

// ---- Maus ----

void Window::set_mouse_confined(bool want) {
    want_clip_ = want && !tiled_;
    update_clip();
}

void Window::release_mouse() {
    if (clipped_) ClipCursor(nullptr);
    clipped_ = false;
    clip_valid_ = false;
}

bool Window::clip_rect(RECT& r) const {
    r = clip_rect_;
    return clip_valid_;
}

void Window::update_clip() {
    // Hintergrundmodus: "vorne" heißt aktiviert per WM_ACTIVATE (der Test schickt es), ClipCursor entfällt.
    const bool dry = background_mode();
    const bool front = dry ? active_ : GetForegroundWindow() == hwnd_ && !IsIconic(hwnd_);
    if (!(want_clip_ && armed_ && front)) {
        release_mouse();
        return;
    }
    // Sichtbares Bild (beim Aufrunden ragt es über die Client-Fläche) in Bildschirmkoordinaten.
    const ViewRect v = fit_view(src_w_, src_h_, width_, height_, integer_);
    RECT r = {v.x > 0 ? v.x : 0, v.y > 0 ? v.y : 0, v.x + v.w < width_ ? v.x + v.w : width_,
              v.y + v.h < height_ ? v.y + v.h : height_};
    POINT org = {0, 0};
    if (dry) {
        // Lage der Client-Fläche aus der vorgemerkten Fensterlage (das echte Fenster ist minimiert).
        RECT fr = {0, 0, 0, 0};
        AdjustWindowRect(&fr, planned_style_, FALSE);
        org = {planned_rect_.left - fr.left, planned_rect_.top - fr.top};
    } else {
        ClientToScreen(hwnd_, &org);
    }
    r = {r.left + org.x, r.top + org.y, r.right + org.x, r.bottom + org.y};
    clip_rect_ = r;
    clip_valid_ = true;
    if (dry) return;
    // Windows hebt die Begrenzung selbst auf (Strg+Alt+Entf, UAC): mit dem echten Stand vergleichen.
    RECT cur;
    if (!GetClipCursor(&cur) || !same_rect(cur, r)) ClipCursor(&r);
    clipped_ = true;
}

LRESULT CALLBACK Window::window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_GETMINMAXINFO) {
        // Kommt schon vor WM_NCCREATE. Ohne Anheben begrenzt Windows Fenster auf die Bildschirmgröße.
        auto* mm = reinterpret_cast<MINMAXINFO*>(lp);
        mm->ptMaxTrackSize.x = 16384;
        mm->ptMaxTrackSize.y = 16384;
        return 0;
    }
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTA*>(lp);
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    if (self && self->hwnd_ == hwnd) return self->handle_message(msg, wp, lp);
    return DefWindowProcA(hwnd, msg, wp, lp);
}

// Hintergrundfenster (minimiert, außerhalb aller Bildschirme) auf den Hauptbildschirm holen oder wieder wegschicken,
// ohne den Fokus selbst zu nehmen (re-playbook Abschnitt 18, "Hintergrundfenster aufrufbar"). Hinein über die
// Fensterlage, denn das Fenster ist minimiert; hinaus erst nach außen schieben, dann minimieren: Windows holt die
// Lage eines minimierten Fensters sonst auf den Bildschirm zurück.
void Window::reveal(bool show) {
    revealed_ = show;
    if (!show) {
        SetWindowPos(hwnd_, HWND_BOTTOM, re::kBackgroundPos, re::kBackgroundPos, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
        quiet::show(hwnd_, SW_SHOWMINNOACTIVE);
        return;
    }
    WINDOWPLACEMENT wp = {};
    wp.length = sizeof(wp);
    RECT area = {};
    if (!GetWindowPlacement(hwnd_, &wp) || !SystemParametersInfoA(SPI_GETWORKAREA, 0, &area, 0)) return;
    const int w = wp.rcNormalPosition.right - wp.rcNormalPosition.left;
    const int h = wp.rcNormalPosition.bottom - wp.rcNormalPosition.top;
    const int x = (std::max)(area.left, area.left + (area.right - area.left - w) / 2);
    const int y = (std::max)(area.top, area.top + (area.bottom - area.top - h) / 2);
    wp.rcNormalPosition = {x, y, x + w, y + h};
    wp.showCmd = SW_SHOWNOACTIVATE;
    SetWindowPlacement(hwnd_, &wp);
}

LRESULT Window::handle_message(UINT msg, WPARAM wp, LPARAM lp) {
    // Wer das Hintergrundfenster in der Taskleiste anklickt, will zusehen; Schließen schickt es wieder weg, der Lauf
    // geht weiter.
    if (background_mode() && !tiled_) {
        const bool restore = !revealed_ && msg == WM_SYSCOMMAND && (wp & 0xFFF0) == SC_RESTORE;
        if (restore || (revealed_ && msg == WM_CLOSE)) {
            reveal(restore);
            return 0;
        }
    }
    switch (msg) {
        case WM_CLOSE:
            closed_ = true;
            return 0;
        case WM_SIZE:
            if (wp == SIZE_MINIMIZED) release_mouse(), armed_ = false;
            if (LOWORD(lp) > 0 && HIWORD(lp) > 0) {
                width_ = LOWORD(lp);
                height_ = HIWORD(lp);
            }
            // Aus der Taskleiste zurückgeholt (WM_ACTIVATE kam noch minimiert): Bildschirmmodus wieder umstellen.
            if (wp != SIZE_MINIMIZED && mode_ == WindowMode::Exclusive && !display_changed_ && !switching_ &&
                !background_mode() && GetForegroundWindow() == hwnd_)
                enter_exclusive();
            return 0;
        case WM_ACTIVATE:
            active_ = LOWORD(wp) != WA_INACTIVE;
            if (LOWORD(wp) == WA_INACTIVE) {
                // Alt-Tab: Maus frei, exklusives Vollbild gibt den Desktopmodus zurück und geht in die Taskleiste.
                release_mouse();
                armed_ = false;
                if (mode_ == WindowMode::Exclusive && !switching_ && !background_mode()) {
                    restore_display();
                    quiet::show(hwnd_, SW_MINIMIZE);
                }
            } else if (!HIWORD(wp) || background_mode()) {
                armed_ = mode_ != WindowMode::Windowed;
                if (mode_ == WindowMode::Exclusive && !display_changed_ && !switching_ && !background_mode())
                    enter_exclusive();
            }
            if (background_mode()) return 0;  // kein SetFocus über DefWindowProc
            break;
        case WM_ENTERSIZEMOVE:
            release_mouse();
            armed_ = false;  // nach dem Ziehen erst wieder mit Klick ins Bild
            break;
        case WM_SETCURSOR:
            if (cursor_hidden_ && LOWORD(lp) == HTCLIENT) {
                SetCursor(nullptr);
                return TRUE;
            }
            break;
        case WM_SYSKEYDOWN:
            // Alt+Enter (Bit 29: Alt gedrückt, Bit 30: Wiederholung). Nicht an DefWindowProc (Menümodus) und nicht in
            // keys_, sonst sähe das Spiel zugleich Eingabe.
            if (wp == VK_RETURN && (lp & (1 << 29))) {
                if (!(lp & (1 << 30)) && !tiled_) {
                    set_mode(mode_ == WindowMode::Windowed ? fullscreen_kind_ : WindowMode::Windowed);
                    mode_changed_ = true;
                }
                return 0;
            }
            keys_[wp & 0xff] = true;
            // F10 ist eine Systemtaste: DefWindowProc öffnete damit beim Loslassen das Systemmenü und fing die
            // folgenden Pfeile und Enter ab. Das interne Menü (game/internal_menu.h) liegt auf F10.
            if (wp == VK_F10) return 0;
            break;
        case WM_SYSCHAR:
            if (wp == VK_RETURN) return 0;  // kein Warnton bei Alt+Enter
            break;
        case WM_KEYDOWN:
            keys_[wp & 0xff] = true;
            // Bit 30: autorepeat. The Esc that closed the internal menu (-game) must not close the window as well.
            if (wp == VK_ESCAPE && escape_closes_ && !(lp & (1 << 30))) closed_ = true;
            break;
        case WM_KEYUP:
        case WM_SYSKEYUP:
            keys_[wp & 0xff] = false;
            if (msg == WM_SYSKEYUP && wp == VK_F10) return 0;  // wie beim Drücken: kein Systemmenü
            break;
        case WM_KILLFOCUS:
            for (bool& k : keys_) k = false;
            mouse_left_ = mouse_right_ = false;
            release_mouse();
            armed_ = false;
            break;
        case WM_MOUSEMOVE:
            mouse_x_ = GET_X_LPARAM(lp);
            mouse_y_ = GET_Y_LPARAM(lp);
            mouse_seen_ = true;
            return 0;
        case WM_LBUTTONDOWN:
            mouse_left_ = true;
            armed_ = true;  // Fenstermodus: erst ein Klick ins Bild fängt die Maus (Titelleiste bleibt greifbar)
            if (!tiled_) SetCapture(hwnd_);
            return 0;
        case WM_LBUTTONUP:
            mouse_left_ = false;
            ReleaseCapture();
            return 0;
        case WM_RBUTTONDOWN:
            mouse_right_ = true;
            armed_ = true;
            return 0;
        case WM_RBUTTONUP:
            mouse_right_ = false;
            return 0;
        case WM_ERASEBKGND:
            return 1;
        default:
            break;
    }
    return DefWindowProcA(hwnd_, msg, wp, lp);
}

}  // namespace silver
