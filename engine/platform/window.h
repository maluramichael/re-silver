#pragma once
#include <string>
#include <vector>

#include "platform/os.h"

namespace silver {

class Surface;

// Fenster, randlos (Popup in Monitorgröße) oder exklusives Vollbild (Bildschirmmodus gewechselt).
enum class WindowMode { Windowed, Borderless, Exclusive };

// Hintergrundmodus für automatische Läufe (-shot, -quit, -input, -background oder SILVER_BACKGROUND=1, gesetzt in
// app/main.cpp): Fenster minimiert ohne Fokus, kein Ton (AudioDevice), Vollbild und Mausfang nur durchgespielt und
// vorgemerkt, nie angewendet (re-playbook Abschnitt 18). Testläufe dürfen niemandem Bildschirm, Maus oder Ton nehmen.
bool background_mode();

// Fehlermeldung für den Nutzer (Windows: MessageBox, macOS: SDL-Meldungsfenster, sonst stderr). Nur für Läufe mit Aufsicht.
void show_error_box(const char* title, const char* text);

#ifdef _WIN32
// Zeichnet s in einen DC der Größe dst_w x dst_h: mittig per fit_view (gfx/viewport.h), Ränder schwarz oder
// unscharf (scratch hält das Randbild). Von Window::present benutzt, im Test mit einem Speicher-DC.
void present_surface(HDC dc, int dst_w, int dst_h, const Surface& s, bool integer, bool blur,
                     std::vector<uint32_t>& scratch);
#endif

// Hauptfenster mit Nachrichtenschleife, Tasten- und Mauszustand. Zeigt einen Surface per GDI (StretchDIBits, auf
// jedem XP vorhanden): mittig, Seitenverhältnis bleibt, auf Wunsch ganzzahlig vergrößert (gfx/viewport.h), Ränder
// schwarz oder unscharf gefüllt. Alt+Enter wechselt zwischen Fenster und Vollbild (docs/module-anzeige.md).
class Window {
public:
    // tile: Kachel des Schaufensters (silver.exe -showcase-window). Das Außenmaß in echten Pixeln ist genau dieses
    // Rechteck; das Fenster erscheint ohne den Fokus zu nehmen, nicht dauerhaft oben, im Hintergrundmodus gar nicht.
    // Alt+Enter wirkt nicht, die Maus wird nie eingefangen.
    Window(const std::string& title, int client_width, int client_height, const RECT* tile = nullptr);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Arbeitet alle anstehenden Nachrichten ab. false, sobald das Fenster geschlossen wurde.
    bool pump_messages();
    void present(const Surface& s);

    // ---- Anzeige ----
    // Größter ganzzahliger Faktor, mit dem ein Fenster für src_w x src_h samt Rahmen auf die Arbeitsfläche passt
    // (mindestens 1). Für fenster_faktor=0 (automatisch).
    static int fitting_scale(int src_w, int src_h);
    void set_mode(WindowMode m);
    // Größe des Bildes, das present zeigen wird (vor dem ersten present; danach gilt das zuletzt gezeigte). Das
    // exklusive Vollbild wählt danach den Bildschirmmodus, die Maus wird auf dieses Bild begrenzt.
    void set_content_size(int w, int h) { src_w_ = w, src_h_ = h; }
    WindowMode mode() const { return mode_; }
    // Welches Vollbild Alt+Enter aus dem Fenster wählt (randlos oder exklusiv).
    void set_fullscreen_kind(WindowMode m) {
        fullscreen_kind_ = m == WindowMode::Exclusive ? m : WindowMode::Borderless;
    }
    // true, wenn seit dem letzten Aufruf per Alt+Enter umgeschaltet wurde (zum Speichern der Einstellung).
    bool take_mode_changed();
    // integer: ganzzahlig vergrößern (sonst einpassen); blur: Ränder unscharf (sonst schwarz).
    void set_presentation(bool integer, bool blur_borders) { integer_ = integer, blur_ = blur_borders; }

    // ---- Maus ----
    // Maus im Bild halten (ClipCursor), solange want gilt, das Fenster vorne ist und (im Fenstermodus) seit der
    // Aktivierung einmal ins Bild geklickt wurde. Jedes Bild aufrufen; Alt-Tab, Minimieren und Verschieben geben
    // die Maus sofort frei.
    void set_mouse_confined(bool want);
    // Windows-Zeiger über der Client-Fläche ausblenden, wenn das Spiel seinen eigenen zeichnet (sonst zwei Zeiger).
    // Über Titelleiste und Rahmen bleibt er sichtbar.
    void set_cursor_hidden(bool hidden) { cursor_hidden_ = hidden; }

    // ---- Prüfen (silver_test, Hintergrundmodus) ----
    // Im Hintergrundmodus werden Modi und Mausfang nur durchgespielt: Fensterlage, Bildschirmmodus und Begrenzung
    // werden vorgemerkt statt angewendet. Außerhalb davon zeigen sie den zuletzt angewendeten Stand.
    RECT planned_rect() const { return planned_rect_; }
    DWORD planned_style() const { return planned_style_; }
    int exclusive_width() const { return exclusive_w_; }  // 0: kein passender Bildschirmmodus, randlos
    int exclusive_height() const { return exclusive_h_; }
    bool clip_rect(RECT& r) const;  // false: Maus frei

    HWND handle() const { return hwnd_; }
    int width() const { return width_; }
    int height() const { return height_; }
    bool key_down(int virtual_key) const { return keys_[virtual_key & 0xff]; }
    // Mausposition in Fensterpixeln.
    int mouse_x() const { return mouse_x_; }
    int mouse_y() const { return mouse_y_; }
    // Mausposition im gezeigten Bild der Größe src_w x src_h (auf das Bild geklemmt).
    void mouse_in(int src_w, int src_h, int& x, int& y) const;
    bool mouse_left() const { return mouse_left_; }
    bool mouse_right() const { return mouse_right_; }
    // true, sobald die Maus einmal über dem Fenster bewegt wurde (vorher ist die Position unbekannt).
    bool mouse_seen() const { return mouse_seen_; }
    // Esc schließt das Fenster (Vorgabe). Das Menü (Frontend) braucht Esc als Taste "zurück".
    void set_escape_closes(bool on) { escape_closes_ = on; }

private:
#ifdef _WIN32
    static LRESULT CALLBACK window_proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle_message(UINT, WPARAM, LPARAM);
#else
    void handle_event(const void* sdl_event);  // SDL_Event, window_sdl.cpp
    void apply_cursor();
#endif
    void place(DWORD style, int x, int y, int w, int h);
    void enter_exclusive();
    void restore_display();
    void release_mouse();
    void update_clip();

    HWND hwnd_ = nullptr;
#ifndef _WIN32
    void* renderer_ = nullptr;  // SDL_Renderer*
    void* texture_ = nullptr;   // SDL_Texture*, Bildspeicher des gezeigten Bildes
    void* backdrop_tex_ = nullptr;
    int texture_w_ = 0, texture_h_ = 0;
    int backdrop_w_ = 0, backdrop_h_ = 0;
#endif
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
    bool tiled_ = false;

    WindowMode mode_ = WindowMode::Windowed;
    WindowMode fullscreen_kind_ = WindowMode::Borderless;
    RECT windowed_rect_ = {};       // Fensterlage vor dem Vollbild
    bool display_changed_ = false;  // exklusiv: Bildschirmmodus ist umgestellt
    bool switching_ = false;
    bool mode_changed_ = false;
    bool integer_ = true;
    bool blur_ = true;
    int src_w_ = 0, src_h_ = 0;  // zuletzt gezeigtes Bild
    std::vector<uint32_t> backdrop_;

    bool cursor_hidden_ = false;
    bool active_ = false;
    RECT planned_rect_ = {};
    DWORD planned_style_ = WS_OVERLAPPEDWINDOW;
    int exclusive_w_ = 0, exclusive_h_ = 0;
    RECT clip_rect_ = {};
    bool clip_valid_ = false;
    bool want_clip_ = false;
    bool armed_ = false;  // Fenstermodus: nach Klick ins Bild
    bool clipped_ = false;
};

}  // namespace silver
