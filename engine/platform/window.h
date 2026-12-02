#pragma once
#include <windows.h>

#include <string>

namespace silver {

class Surface;

// Hauptfenster mit Nachrichtenschleife, Tasten- und Mauszustand. Zeigt einen Surface per GDI
// (StretchDIBits, auf jedem XP vorhanden), skaliert auf die Fenstergröße.
class Window {
public:
    Window(const std::string& title, int client_width, int client_height);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Arbeitet alle anstehenden Nachrichten ab. false, sobald das Fenster geschlossen wurde.
    bool pump_messages();
    void present(const Surface& s);

    HWND handle() const { return hwnd_; }
    int width() const { return width_; }
    int height() const { return height_; }
    bool key_down(int virtual_key) const { return keys_[virtual_key & 0xff]; }
    // Mausposition in Fensterpixeln.
    int mouse_x() const { return mouse_x_; }
    int mouse_y() const { return mouse_y_; }
    bool mouse_left() const { return mouse_left_; }
    bool mouse_right() const { return mouse_right_; }
    // true, sobald die Maus einmal über dem Fenster bewegt wurde (vorher ist die Position unbekannt).
    bool mouse_seen() const { return mouse_seen_; }
    // Esc schließt das Fenster (Vorgabe). Das Menü (Frontend) braucht Esc als Taste "zurück".
    void set_escape_closes(bool on) { escape_closes_ = on; }

private:
    static LRESULT CALLBACK window_proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle_message(UINT, WPARAM, LPARAM);

    HWND hwnd_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    bool closed_ = false;
    bool keys_[256] = {};
    int mouse_x_ = 0;
    int mouse_y_ = 0;
    bool mouse_left_ = false;
    bool mouse_right_ = false;
    bool mouse_seen_ = false;
    bool escape_closes_ = true;
};

}  // namespace silver
