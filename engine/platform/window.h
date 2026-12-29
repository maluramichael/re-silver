#pragma once
#include <memory>
#include <string>
#include <vector>

#include "platform/os.h"
#include "re/perf.h"
#ifndef _WIN32
#include "re/sdl/window.h"
#endif

namespace silver {

class Surface;
class D3d9Presenter;

// Fenster, randlos (Popup in Monitorgröße) oder exklusives Vollbild (Bildschirmmodus gewechselt).
#ifdef _WIN32
enum class WindowMode { Windowed, Borderless, Exclusive };
#else
using WindowMode = re::WindowMode;
#endif

// Hintergrundmodus für automatische Läufe (-shot, -quit, -input, -background oder SILVER_BACKGROUND=1, gesetzt in
// app/main.cpp): Fenster minimiert ohne Fokus, kein Ton (AudioDevice), Vollbild und Mausfang nur durchgespielt und
// vorgemerkt, nie angewendet (re-playbook Abschnitt 18). Testläufe dürfen niemandem Bildschirm, Maus oder Ton nehmen.
bool background_mode();

// Fehlermeldung für den Nutzer (Windows: MessageBox, macOS: SDL-Meldungsfenster über anvil, sonst stderr). Nur für
// Läufe mit Aufsicht.
void show_error_box(const char* title, const char* text);

#ifdef _WIN32
// Zeichnet s in einen DC der Größe dst_w x dst_h: mittig per fit_view (gfx/viewport.h), Ränder schwarz oder
// unscharf (scratch hält das Randbild). Von Window::present benutzt, im Test mit einem Speicher-DC.
// overlay: the performance display, drawn over the picture (nullptr: none).
void present_surface(HDC dc, int dst_w, int dst_h, const Surface& s, bool integer, bool blur,
                     std::vector<uint32_t>& scratch, const re::perf::Image* overlay = nullptr);
#endif

#ifdef _WIN32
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
    // Performance display (re/perf.h) that present draws on the shown picture, never into s; nullptr: none. It must
    // live as long as it is set.
    void set_overlay(re::perf::Display* overlay) { overlay_ = overlay; }

    // ---- Anzeige ----
    // Größter ganzzahliger Faktor, mit dem ein Fenster für src_w x src_h samt Rahmen auf die Arbeitsfläche passt
    // (mindestens 1). Für window_scale=0 (automatisch).
    static int fitting_scale(int src_w, int src_h);
    void set_mode(WindowMode m);
    // Größe des Bildes, das present zeigen wird (vor dem ersten present; danach gilt das zuletzt gezeigte). Das
    // exklusive Vollbild wählt danach den Bildschirmmodus, die Maus wird auf dieses Bild begrenzt.
    void set_content_size(int w, int h) { src_w_ = w, src_h_ = h; }
    // Bildschirmmodus, den das exklusive Vollbild zuerst versucht (silver.ini width=/height=, 0: keiner).
    void set_exclusive_size(int w, int h) { want_w_ = w, want_h_ = h; }
    WindowMode mode() const { return mode_; }
    // Welches Vollbild Alt+Enter aus dem Fenster wählt (randlos oder exklusiv).
    void set_fullscreen_kind(WindowMode m) {
        fullscreen_kind_ = m == WindowMode::Exclusive ? m : WindowMode::Borderless;
    }
    // true, wenn seit dem letzten Aufruf per Alt+Enter umgeschaltet wurde (zum Speichern der Einstellung).
    bool take_mode_changed();
    // integer: ganzzahlig vergrößern (sonst einpassen); blur: Ränder unscharf (sonst schwarz).
    void set_presentation(bool integer, bool blur_borders) { integer_ = integer, blur_ = blur_borders; }
    // Ausgabe: Direct3D 9 (nur anzeigen und auf der Grafikkarte skalieren, smooth: bilinear statt Punkt) oder GDI. Ohne
    // Gerät und bei Fehlern bleibt es bei GDI. Direct3D füllt Ränder schwarz (kein blur_borders). Im Hintergrundmodus
    // zeigt Direct3D in ein verborgenes Fenster der gleichen Größe: nichts erscheint, read_presented liest das Bild.
    void set_output(bool direct3d, bool smooth);
    // Womit zuletzt gezeigt wurde, für das Protokoll: "GDI", "Direct3D 9, <Karte>" oder "GDI (Grund)".
    std::string output_info() const;
    // Was Direct3D zuletzt gezeigt hat, in Fenstergröße (GetRenderTargetData). false unter GDI.
    bool read_presented(Surface& out);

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
    // Moves the pointer to a pixel of that image. In background mode only the position the game reads changes.
    void set_mouse_in(int src_w, int src_h, int x, int y);
    bool mouse_left() const { return mouse_left_; }
    bool mouse_right() const { return mouse_right_; }
    // true, sobald die Maus einmal über dem Fenster bewegt wurde (vorher ist die Position unbekannt).
    bool mouse_seen() const { return mouse_seen_; }
    // Esc schließt das Fenster (Vorgabe). Das Menü (Frontend) braucht Esc als Taste "zurück".
    void set_escape_closes(bool on) { escape_closes_ = on; }

private:
    static LRESULT CALLBACK window_proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle_message(UINT, WPARAM, LPARAM);
    void place(DWORD style, int x, int y, int w, int h);
    void reveal(bool show);
    void enter_exclusive();
    void restore_display();
    void release_mouse();
    void update_clip();

    HWND hwnd_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    bool closed_ = false;
    bool revealed_ = false;  // Hintergrundfenster: vom Benutzer über die Taskleiste auf den Bildschirm geholt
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
    bool want_d3d_ = false, smooth_ = false, d3d_tried_ = false;
    HWND output_window();
    bool present_direct3d(const Surface& s, const re::perf::Image* overlay);
    re::perf::Display* overlay_ = nullptr;
    std::unique_ptr<D3d9Presenter> d3d_;
    HWND probe_ = nullptr;    // Hintergrundmodus: Ziel für Direct3D, nie gezeigt
    bool presented_ = false;  // das letzte Bild kam über Direct3D an
    std::string d3d_note_;    // warum GDI, wenn Direct3D gewünscht war

    bool cursor_hidden_ = false;
    bool active_ = false;
    RECT planned_rect_ = {};
    DWORD planned_style_ = WS_OVERLAPPEDWINDOW;
    int exclusive_w_ = 0, exclusive_h_ = 0;
    int want_w_ = 0, want_h_ = 0;  // set_exclusive_size
    RECT clip_rect_ = {};
    bool clip_valid_ = false;
    bool want_clip_ = false;
    bool armed_ = false;  // Fenstermodus: nach Klick ins Bild
    bool clipped_ = false;
};

#else  // macOS: dünner Adapter auf re::sdl::Window (anvil), gleiche öffentliche Schnittstelle

// Fenster und Bildausgabe über SDL2 (re/sdl/window.h, dort Verhalten und Einzelheiten): Das Spielbild liegt als Textur
// im Fenster, mittig mit dem Faktor aus gfx/viewport.h (nearest), Ränder schwarz oder unscharf, Alt+Enter (Option,
// Cmd) wechselt zwischen Fenster und Vollbild. Der Hintergrundmodus liest SILVER_BACKGROUND. Das Spiel kennt nur diese
// Klasse, die Aufrufer in app/ und tests/ sind für beide Plattformen dieselben.
class Window {
public:
    Window(const std::string& title, int client_width, int client_height, const RECT* tile = nullptr);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    bool pump_messages() { return win_->pump_messages(); }
    void present(const Surface& s);
    void set_overlay(re::perf::Display* overlay) { win_->set_overlay(overlay); }

    static int fitting_scale(int src_w, int src_h);
    void set_mode(WindowMode m) { win_->set_mode(m); }
    void set_content_size(int w, int h) { win_->set_content_size(w, h); }
    void set_exclusive_size(int, int) {}  // SDL kennt nur randlos
    WindowMode mode() const { return win_->mode(); }
    void set_fullscreen_kind(WindowMode m) { win_->set_fullscreen_kind(m); }
    bool take_mode_changed() { return win_->take_mode_changed(); }
    void set_presentation(bool integer, bool blur_borders) {
        integer_ = integer;
        win_->set_presentation(integer, blur_borders);
    }
    void set_output(bool, bool) {}  // SDL zeichnet selbst über die Grafikkarte
    std::string output_info() const { return "SDL"; }
    bool read_presented(Surface&) { return false; }

    void set_mouse_confined(bool want) { win_->set_mouse_confined(want); }
    void set_cursor_hidden(bool hidden) { win_->set_cursor_hidden(hidden); }

    RECT planned_rect() const { return win_->planned_rect(); }
    // Win32-Stil als Merker (SDL kennt keine): Fenster oder Popup.
    DWORD planned_style() const { return mode() == WindowMode::Windowed ? WS_OVERLAPPEDWINDOW : WS_POPUP; }
    int exclusive_width() const { return win_->exclusive_width(); }  // immer 0: "exklusiv" ist randlos
    int exclusive_height() const { return win_->exclusive_height(); }
    bool clip_rect(RECT& r) const { return win_->clip_rect(r); }

    HWND handle() const { return win_->native_handle(); }
    int width() const { return win_->width(); }
    int height() const { return win_->height(); }
    bool key_down(int virtual_key) const { return win_->key_down(virtual_key); }
    int mouse_x() const { return win_->mouse_x(); }
    int mouse_y() const { return win_->mouse_y(); }
    void mouse_in(int src_w, int src_h, int& x, int& y) const { win_->mouse_in(src_w, src_h, x, y); }
    // Moves the pointer to a pixel of that image. In background mode only the position the game reads changes.
    void set_mouse_in(int src_w, int src_h, int x, int y) const;
    bool mouse_left() const { return win_->mouse_left(); }
    bool mouse_right() const { return win_->mouse_right(); }
    bool mouse_seen() const { return win_->mouse_seen(); }
    void set_escape_closes(bool on) { win_->set_escape_closes(on); }

private:
    std::unique_ptr<re::sdl::Window> win_;
    bool integer_ = true;  // as in re::sdl::Window, for set_mouse_in
};

#endif  // _WIN32

}  // namespace silver
