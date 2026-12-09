// Fenster und Bildausgabe auf macOS über SDL2 (Gegenstück zu window.cpp, GDI). Gleiche öffentliche Schnittstelle
// (window.h): Das Spielbild liegt als Textur im Fenster, mittig mit dem Faktor aus gfx/viewport.h (nearest, wie
// StretchDIBits COLORONCOLOR), Ränder schwarz oder unscharf. Alt+Enter (Option+Enter, Cmd+Enter) wechselt zwischen Fenster
// und Vollbild. Alle Größen sind echte Pixel: auf Retina-Bildschirmen ist das Fenster in Punkten halb so groß, so
// bleibt "ganzzahlig vergrößern" ganzzahlig.
#include <SDL.h>

#include <stdexcept>

#include "gfx/surface.h"
#include "gfx/viewport.h"
#include "platform/sdl_keymap.h"
#include "platform/window.h"
#include "re/background.h"

namespace silver {
namespace {

SDL_Window* sdl_window(void* h) {
    return static_cast<SDL_Window*>(h);
}
SDL_Renderer* sdl_renderer(void* h) {
    return static_cast<SDL_Renderer*>(h);
}
SDL_Texture* sdl_texture(void* h) {
    return static_cast<SDL_Texture*>(h);
}

// SDL_InitSubSystem zählt mit: jedes Fenster und jede Abfrage hält das Videosystem, solange es lebt.
void init_video() {
    // Hintergrundmodus: kein Dock-Eintrag, kein Vordergrund (SDL_MAC_BACKGROUND_APP vor dem ersten SDL_Init).
    if (background_mode()) SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "1");
    if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0)
        throw std::runtime_error(std::string("SDL Video: ") + SDL_GetError());
}

class VideoRef {
public:
    VideoRef() { init_video(); }
    ~VideoRef() { SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS); }
    VideoRef(const VideoRef&) = delete;
    VideoRef& operator=(const VideoRef&) = delete;
};

}  // namespace

bool background_mode() {
    return re::background_mode("SILVER_BACKGROUND");
}

void show_error_box(const char* title, const char* text) {
    std::fprintf(stderr, "%s: %s\n", title, text);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, text, nullptr);
}

Window::Window(const std::string& title, int client_width, int client_height, const RECT* tile) {
    init_video();
    tiled_ = tile != nullptr;
    const bool hidden = background_mode();
    Uint32 flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (hidden) flags |= SDL_WINDOW_HIDDEN;
    int x = SDL_WINDOWPOS_CENTERED, y = SDL_WINDOWPOS_CENTERED;
    int w = client_width, h = client_height;
    if (tile) x = tile->left, y = tile->top, w = tile->right - tile->left, h = tile->bottom - tile->top;
    SDL_Window* win = SDL_CreateWindow(title.c_str(), x, y, w, h, flags);
    if (!win) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
        throw std::runtime_error(std::string("Fenster ließ sich nicht anlegen: ") + SDL_GetError());
    }
    hwnd_ = win;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");  // nearest
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, hidden ? SDL_RENDERER_SOFTWARE : SDL_RENDERER_ACCELERATED);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) {
        SDL_DestroyWindow(win);
        SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
        throw std::runtime_error(std::string("Renderer ließ sich nicht anlegen: ") + SDL_GetError());
    }
    renderer_ = ren;
    int pw = 0, ph = 0;
    SDL_GetRendererOutputSize(ren, &pw, &ph);
    width_ = pw > 0 ? pw : client_width;
    height_ = ph > 0 ? ph : client_height;
    src_w_ = client_width, src_h_ = client_height;
    planned_rect_ = {x, y, x + w, y + h};
    active_ = !hidden;
}

Window::~Window() {
    release_mouse();
    if (backdrop_tex_) SDL_DestroyTexture(sdl_texture(backdrop_tex_));
    if (texture_) SDL_DestroyTexture(sdl_texture(texture_));
    if (renderer_) SDL_DestroyRenderer(sdl_renderer(renderer_));
    if (hwnd_) SDL_DestroyWindow(sdl_window(hwnd_));
    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
}

int Window::fitting_scale(int src_w, int src_h) {
    if (src_w <= 0 || src_h <= 0) return 1;
    VideoRef video;
    SDL_Rect usable = {};
    if (SDL_GetDisplayUsableBounds(0, &usable) != 0) return 1;
    // Fensterrahmen (Titelleiste) in Punkten, grob: SDL meldet ihn erst nach dem Anlegen.
    constexpr int kFrame = 40;
    for (int k = 8; k > 1; --k)
        if (src_w * k <= usable.w && src_h * k + kFrame <= usable.h) return k;
    return 1;
}

bool Window::pump_messages() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) handle_event(&e);
    // Zeiger ausblenden, wenn das Spiel seinen eigenen zeichnet.
    const bool shown = SDL_ShowCursor(SDL_QUERY) == SDL_ENABLE;
    if (shown == cursor_hidden_) SDL_ShowCursor(cursor_hidden_ ? SDL_DISABLE : SDL_ENABLE);
    update_clip();
    return !closed_;
}

void Window::handle_event(const void* ev) {
    const SDL_Event& e = *static_cast<const SDL_Event*>(ev);
    auto pixel_x = [&](int px) {
        int ww = 0, wh = 0;
        SDL_GetWindowSize(sdl_window(hwnd_), &ww, &wh);
        return ww > 0 ? int(double(px) * width_ / ww) : px;
    };
    auto pixel_y = [&](int py) {
        int ww = 0, wh = 0;
        SDL_GetWindowSize(sdl_window(hwnd_), &ww, &wh);
        return wh > 0 ? int(double(py) * height_ / wh) : py;
    };
    switch (e.type) {
        case SDL_QUIT:
            closed_ = true;
            break;
        case SDL_WINDOWEVENT:
            switch (e.window.event) {
                case SDL_WINDOWEVENT_CLOSE:
                    closed_ = true;
                    break;
                case SDL_WINDOWEVENT_SIZE_CHANGED:
                case SDL_WINDOWEVENT_RESIZED: {
                    int pw = 0, ph = 0;
                    SDL_GetRendererOutputSize(sdl_renderer(renderer_), &pw, &ph);
                    if (pw > 0 && ph > 0) width_ = pw, height_ = ph;
                    break;
                }
                case SDL_WINDOWEVENT_FOCUS_GAINED:
                    active_ = true;
                    break;
                case SDL_WINDOWEVENT_FOCUS_LOST:
                case SDL_WINDOWEVENT_MINIMIZED:
                    active_ = false;
                    for (bool& k : keys_) k = false;
                    mouse_left_ = mouse_right_ = false;
                    release_mouse();
                    armed_ = false;
                    break;
                default:
                    break;
            }
            break;
        case SDL_KEYDOWN: {
            const SDL_Keycode key = e.key.keysym.sym;
            // Alt+Enter (Option) und Cmd+Enter wechseln zwischen Fenster und Vollbild, ohne dass das Spiel Enter sieht.
            if ((key == SDLK_RETURN || key == SDLK_KP_ENTER) && (e.key.keysym.mod & (KMOD_ALT | KMOD_GUI))) {
                if (!e.key.repeat && !tiled_) {
                    set_mode(mode_ == WindowMode::Windowed ? fullscreen_kind_ : WindowMode::Windowed);
                    mode_changed_ = true;
                }
                break;
            }
            const int vk = vk_from_sdl_key(key);
            if (vk) keys_[vk & 0xff] = true;
            if (vk == VK_ESCAPE && escape_closes_) closed_ = true;
            break;
        }
        case SDL_KEYUP: {
            const int vk = vk_from_sdl_key(e.key.keysym.sym);
            if (vk) keys_[vk & 0xff] = false;
            break;
        }
        case SDL_MOUSEMOTION:
            mouse_x_ = pixel_x(e.motion.x);
            mouse_y_ = pixel_y(e.motion.y);
            mouse_seen_ = true;
            break;
        case SDL_MOUSEBUTTONDOWN:
            mouse_x_ = pixel_x(e.button.x), mouse_y_ = pixel_y(e.button.y), mouse_seen_ = true;
            if (e.button.button == SDL_BUTTON_LEFT) mouse_left_ = true;
            if (e.button.button == SDL_BUTTON_RIGHT) mouse_right_ = true;
            armed_ = true;  // Fenstermodus: erst ein Klick ins Bild fängt die Maus
            break;
        case SDL_MOUSEBUTTONUP:
            if (e.button.button == SDL_BUTTON_LEFT) mouse_left_ = false;
            if (e.button.button == SDL_BUTTON_RIGHT) mouse_right_ = false;
            break;
        default:
            break;
    }
}

void Window::present(const Surface& s) {
    src_w_ = s.width(), src_h_ = s.height();
    if (background_mode()) return;  // -shot liest das Surface, gezeichnet wird nicht
    SDL_Renderer* ren = sdl_renderer(renderer_);
    if (!texture_ || texture_w_ != s.width() || texture_h_ != s.height()) {
        if (texture_) SDL_DestroyTexture(sdl_texture(texture_));
        texture_ = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, s.width(), s.height());
        if (!texture_) throw std::runtime_error(std::string("Textur: ") + SDL_GetError());
        texture_w_ = s.width(), texture_h_ = s.height();
    }
    SDL_UpdateTexture(sdl_texture(texture_), nullptr, s.pixels(), s.width() * 4);

    int dw = 0, dh = 0;
    SDL_GetRendererOutputSize(ren, &dw, &dh);
    if (dw > 0 && dh > 0) width_ = dw, height_ = dh;
    const ViewRect r = fit_view(s.width(), s.height(), width_, height_, integer_);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    const bool borders = r.x > 0 || r.y > 0 || r.x + r.w < width_ || r.y + r.h < height_;
    if (borders && blur_) {
        // Randbild in einem Viertel der Auflösung gerechnet und gestreckt: unscharf ist es ohnehin.
        const int bw = (width_ + 3) / 4, bh = (height_ + 3) / 4;
        make_backdrop(s.pixels(), s.width(), s.height(), bw, bh, backdrop_);
        if (!backdrop_tex_ || backdrop_w_ != bw || backdrop_h_ != bh) {
            if (backdrop_tex_) SDL_DestroyTexture(sdl_texture(backdrop_tex_));
            backdrop_tex_ = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, bw, bh);
            if (backdrop_tex_) SDL_SetTextureScaleMode(sdl_texture(backdrop_tex_), SDL_ScaleModeLinear);
            backdrop_w_ = bw, backdrop_h_ = bh;
        }
        if (backdrop_tex_) {
            SDL_UpdateTexture(sdl_texture(backdrop_tex_), nullptr, backdrop_.data(), bw * 4);
            SDL_RenderCopy(ren, sdl_texture(backdrop_tex_), nullptr, nullptr);
        }
    }
    const SDL_Rect dst = {r.x, r.y, r.w, r.h};
    SDL_RenderCopy(ren, sdl_texture(texture_), nullptr, &dst);
    SDL_RenderPresent(ren);
}

void Window::mouse_in(int src_w, int src_h, int& x, int& y) const {
    const ViewRect r = fit_view(src_w, src_h, width_, height_, integer_);
    x = r.w > 0 ? (mouse_x_ - r.x) * src_w / r.w : 0;
    y = r.h > 0 ? (mouse_y_ - r.y) * src_h / r.h : 0;
    x = x < 0 ? 0 : (x >= src_w ? src_w - 1 : x);
    y = y < 0 ? 0 : (y >= src_h ? src_h - 1 : y);
}

// ---- Anzeige ----

void Window::set_mode(WindowMode m) {
    if (m == mode_) return;
    release_mouse();
    mode_ = m;
    armed_ = m != WindowMode::Windowed;
    planned_style_ = m == WindowMode::Windowed ? WS_OVERLAPPEDWINDOW : WS_POPUP;
    exclusive_w_ = exclusive_h_ = 0;  // macOS: kein Wechsel des Bildschirmmodus, "exklusiv" ist randlos in Desktopgröße
    if (background_mode()) return;    // nur vormerken
    SDL_SetWindowFullscreen(sdl_window(hwnd_), m == WindowMode::Windowed ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
    int pw = 0, ph = 0;
    SDL_GetRendererOutputSize(sdl_renderer(renderer_), &pw, &ph);
    if (pw > 0 && ph > 0) width_ = pw, height_ = ph;
}

void Window::place(DWORD, int, int, int, int) {}
void Window::enter_exclusive() {}
void Window::restore_display() {}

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
    if (clipped_ && hwnd_) SDL_SetWindowMouseGrab(sdl_window(hwnd_), SDL_FALSE);
    clipped_ = false;
    clip_valid_ = false;
}

bool Window::clip_rect(RECT& r) const {
    r = clip_rect_;
    return clip_valid_;
}

void Window::update_clip() {
    if (!(want_clip_ && armed_ && active_) || background_mode()) {
        release_mouse();
        return;
    }
    if (clipped_) return;
    SDL_SetWindowMouseGrab(sdl_window(hwnd_), SDL_TRUE);
    clipped_ = true;
    clip_valid_ = true;
}

}  // namespace silver
