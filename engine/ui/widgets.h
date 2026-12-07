#pragma once
#include <string>
#include <vector>

#include "assets/image.h"
#include "ui/font.h"
#include "ui/sprite_set.h"
#include "ui/ui_input.h"

namespace silver {
class Surface;
}

namespace silver::ui {

// Pixelgenaue Trefferprüfung auf ein Spritebild mit Anker (ax, ay): true, wenn (px, py) auf einem deckenden
// Pixel liegt. Die Deckmaske kommt aus dem SPR (Lauflängen oder Maske).
bool hit_sprite(const SpriteSet& set, int frame, int ax, int ay, int px, int py);

// Knopf mit Text oder Bild. Ausgelöst wird beim Loslassen über dem Knopf, wenn er auch dort gedrückt wurde
// (übliche Bedienung; wie das Original auslöst, ist offen).
class Button {
public:
    Button() = default;
    Button(int id, Rect rect, std::string label) : id_(id), rect_(rect), label_(std::move(label)) {}

    int id() const { return id_; }
    const Rect& rect() const { return rect_; }
    void set_rect(const Rect& r) { rect_ = r; }
    const std::string& label() const { return label_; }
    void set_label(std::string l) { label_ = std::move(l); }
    bool hover() const { return hover_; }
    bool pressed() const { return pressed_; }
    bool enabled() const { return enabled_; }
    void set_enabled(bool e) { enabled_ = e; }
    // Optional: Bild als Trefferfläche (pixelgenau), Anker in der Mitte des Rechtecks.
    void set_sprite(const SpriteSet* set, int frame) {
        sprite_ = set;
        frame_ = frame;
    }

    bool hit(int x, int y) const;
    // Verarbeitet die Eingabe; true, wenn der Knopf in diesem Takt ausgelöst wurde.
    bool update(const UiInput& in);
    // Text mittig im Rechteck, normal/hervorgehoben in zwei Paletten.
    void draw_text(Surface& s, const Font& font, const Palette& normal, const Palette& hot) const;

private:
    int id_ = 0;
    Rect rect_;
    std::string label_;
    bool hover_ = false;
    bool pressed_ = false;
    bool enabled_ = true;
    const SpriteSet* sprite_ = nullptr;
    int frame_ = -1;
};

// Schieber mit slider.spr (belegt als Bilder: 0 Leiste 160x16 um die Mitte verankert, 1 und 2 Griffe 6x20 und
// 9x20). Wert 0 bis max; die Leiste läuft über die Bildbreite (Lage des Griffs vermutet).
class Slider {
public:
    Slider() = default;
    Slider(int id, int center_x, int center_y, int max_value, int value);

    int id() const { return id_; }
    int value() const { return value_; }
    void set_value(int v);
    int max_value() const { return max_; }
    const Rect& rect() const { return rect_; }
    // Wert an einer x-Position (geklemmt).
    int value_at(int x) const;
    int knob_x() const;
    bool hit(int x, int y) const { return rect_.contains(x, y); }
    // true, wenn sich der Wert geändert hat. Ziehen mit gedrückter Taste.
    bool update(const UiInput& in);
    void draw(Surface& s, const SpriteSet& slider, const Palette& pal) const;

private:
    int id_ = 0;
    int cx_ = 0, cy_ = 0;
    Rect rect_;
    int max_ = 100;
    int value_ = 0;
    bool dragging_ = false;
};

// Liste mit Zeilen gleicher Höhe, Rollen mit Pfeiltasten oder Bild auf/ab (Spielstände: "Mit den Pfeiltasten
// blättern", Handbuch S. 4).
class ListBox {
public:
    ListBox() = default;
    ListBox(int id, Rect rect, int row_height);

    int id() const { return id_; }
    const Rect& rect() const { return rect_; }
    void set_items(std::vector<std::string> items);
    const std::vector<std::string>& items() const { return items_; }
    int selected() const { return selected_; }
    void set_selected(int i);
    int first() const { return first_; }
    int visible_rows() const { return row_h_ > 0 ? rect_.h / row_h_ : 0; }
    // Zeile unter (x, y), -1 außerhalb oder unter der letzten Zeile.
    int row_at(int x, int y) const;
    // Liefert die angeklickte Zeile oder -1; Pfeiltasten bewegen die Auswahl.
    int update(const UiInput& in);
    void draw(Surface& s, const Font& font, const Palette& normal, const Palette& hot) const;

private:
    void scroll_to_selected();

    int id_ = 0;
    Rect rect_;
    int row_h_ = 16;
    std::vector<std::string> items_;
    int selected_ = -1;
    int hover_ = -1;
    int first_ = 0;
};

}  // namespace silver::ui
