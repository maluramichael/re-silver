// Fenster und Bildausgabe auf macOS (Gegenstück zu window.cpp, GDI): ein dünner Adapter auf re::sdl::Window aus anvil
// (anvil::sdl). Fenster, Eingabe, Vollbild, Mausfang und Bildausgabe (Textur, ganzzahlige Vergrößerung, unscharfe
// Ränder) leben dort; das Spiel liefert nur die Umgebungsvariable SILVER_BACKGROUND und gibt das Surface weiter.
// Gleiche öffentliche Schnittstelle wie unter Windows (window.h).
#include <string>

#include "gfx/surface.h"
#include "platform/window.h"
#include "re/background.h"

namespace silver {
namespace {
constexpr const char* kBackgroundEnv = "SILVER_BACKGROUND";
}  // namespace

bool background_mode() {
    return re::background_mode(kBackgroundEnv);
}

void show_error_box(const char* title, const char* text) {
    if (!background_mode()) re::sdl::show_error_box(title, text);
}

Window::Window(const std::string& title, int client_width, int client_height, const RECT* tile)
    : win_(new re::sdl::Window(title, client_width, client_height, tile, kBackgroundEnv)) {}

Window::~Window() = default;

int Window::fitting_scale(int src_w, int src_h) {
    return re::sdl::Window::fitting_scale(src_w, src_h, kBackgroundEnv);
}

void Window::present(const Surface& s) {
    win_->present(s.pixels(), s.width(), s.height());
}

}  // namespace silver
