#include "platform/window.h"

#include <windowsx.h>

#include <stdexcept>

#include "gfx/surface.h"

namespace silver {
namespace {
const char kClassName[] = "SilverEngineWindow";
}

Window::Window(const std::string& title, int client_width, int client_height) {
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
    hwnd_ = CreateWindowA(kClassName, title.c_str(), style, CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left,
                          rc.bottom - rc.top, nullptr, nullptr, inst, this);
    if (!hwnd_) throw std::runtime_error("Fenster ließ sich nicht anlegen");
    width_ = client_width;
    height_ = client_height;
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);
}

Window::~Window() {
    if (hwnd_) DestroyWindow(hwnd_);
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

void Window::present(const Surface& s) {
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = s.width();
    bi.bmiHeader.biHeight = -s.height();  // oben nach unten
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    HDC dc = GetDC(hwnd_);
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, 0, 0, width_, height_, 0, 0, s.width(), s.height(), s.pixels(), &bi, DIB_RGB_COLORS, SRCCOPY);
    ReleaseDC(hwnd_, dc);
}

LRESULT CALLBACK Window::window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTA*>(lp);
        SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    if (self && self->hwnd_ == hwnd) return self->handle_message(msg, wp, lp);
    return DefWindowProcA(hwnd, msg, wp, lp);
}

LRESULT Window::handle_message(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CLOSE:
        closed_ = true;
        return 0;
    case WM_SIZE:
        if (LOWORD(lp) > 0 && HIWORD(lp) > 0) {
            width_ = LOWORD(lp);
            height_ = HIWORD(lp);
        }
        return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        keys_[wp & 0xff] = true;
        if (wp == VK_ESCAPE && escape_closes_) closed_ = true;
        break;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        keys_[wp & 0xff] = false;
        break;
    case WM_KILLFOCUS:
        for (bool& k : keys_) k = false;
        mouse_left_ = mouse_right_ = false;
        break;
    case WM_MOUSEMOVE:
        mouse_x_ = GET_X_LPARAM(lp);
        mouse_y_ = GET_Y_LPARAM(lp);
        mouse_seen_ = true;
        return 0;
    case WM_LBUTTONDOWN:
        mouse_left_ = true;
        SetCapture(hwnd_);
        return 0;
    case WM_LBUTTONUP:
        mouse_left_ = false;
        ReleaseCapture();
        return 0;
    case WM_RBUTTONDOWN:
        mouse_right_ = true;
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
