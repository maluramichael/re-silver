#include "ui/widgets.h"

#include <algorithm>

#include "gfx/surface.h"

namespace silver::ui {

bool hit_sprite(const SpriteSet& set, int frame, int ax, int ay, int px, int py) {
    if (!set.valid(frame)) return false;
    Rect b = set.bounds(frame, ax, ay);
    if (!b.contains(px, py)) return false;
    const SpriteImage& img = set.image(frame);
    return img.opaque[size_t(py - b.y) * img.image.width + size_t(px - b.x)] != 0;
}

bool Button::hit(int x, int y) const {
    if (sprite_) return hit_sprite(*sprite_, frame_, rect_.x + rect_.w / 2, rect_.y + rect_.h / 2, x, y);
    return rect_.contains(x, y);
}

bool Button::update(const UiInput& in) {
    if (!enabled_) {
        hover_ = pressed_ = false;
        return false;
    }
    hover_ = hit(in.mouse_x, in.mouse_y);
    if (in.left_pressed && hover_) pressed_ = true;
    bool fired = false;
    if (in.left_released) {
        fired = pressed_ && hover_;
        pressed_ = false;
    }
    if (!in.left_down && !in.left_released) pressed_ = false;
    return fired;
}

void Button::draw_text(Surface& s, const Font& font, const Palette& normal, const Palette& hot) const {
    const int w = font.text_width(label_);
    const int x = rect_.x + (rect_.w - w) / 2;
    const int y = rect_.y + (rect_.h - font.line_height()) / 2 + (pressed_ ? 1 : 0);
    font.draw(s, (hover_ || pressed_) && enabled_ ? hot : normal, x, y, label_);
}

Slider::Slider(int id, int center_x, int center_y, int max_value, int value)
    : id_(id), cx_(center_x), cy_(center_y), max_(std::max(1, max_value)) {
    // Bild 0 von slider.spr: 160x16, links -79, oben -7.
    rect_ = {cx_ - 79, cy_ - 9, 160, 20};
    set_value(value);
}

void Slider::set_value(int v) {
    value_ = std::clamp(v, 0, max_);
}

int Slider::value_at(int x) const {
    const int x0 = rect_.x + 4, x1 = rect_.right() - 5;  // Griff bleibt innerhalb des Rahmens
    if (x <= x0) return 0;
    if (x >= x1) return max_;
    return int((int64_t(x - x0) * max_ + (x1 - x0) / 2) / (x1 - x0));
}

int Slider::knob_x() const {
    const int x0 = rect_.x + 4, x1 = rect_.right() - 5;
    return x0 + int(int64_t(value_) * (x1 - x0) / max_);
}

bool Slider::update(const UiInput& in) {
    if (in.left_pressed && hit(in.mouse_x, in.mouse_y)) dragging_ = true;
    if (!in.left_down) dragging_ = false;
    if (!dragging_ && !(in.left_pressed && hit(in.mouse_x, in.mouse_y))) return false;
    int v = value_at(in.mouse_x);
    if (v == value_) return false;
    value_ = v;
    return true;
}

void Slider::draw(Surface& s, const SpriteSet& slider, const Palette& pal) const {
    slider.draw(s, pal, 0, cx_, cy_);
    slider.draw(s, pal, dragging_ ? 2 : 1, knob_x(), cy_);
}

ListBox::ListBox(int id, Rect rect, int row_height) : id_(id), rect_(rect), row_h_(std::max(1, row_height)) {}

void ListBox::set_items(std::vector<std::string> items) {
    items_ = std::move(items);
    if (selected_ >= int(items_.size())) selected_ = int(items_.size()) - 1;
    first_ = std::min(first_, std::max(0, int(items_.size()) - visible_rows()));
}

void ListBox::set_selected(int i) {
    selected_ = items_.empty() ? -1 : std::clamp(i, 0, int(items_.size()) - 1);
    scroll_to_selected();
}

void ListBox::scroll_to_selected() {
    if (selected_ < 0) return;
    if (selected_ < first_) first_ = selected_;
    if (selected_ >= first_ + visible_rows()) first_ = selected_ - visible_rows() + 1;
}

int ListBox::row_at(int x, int y) const {
    if (!rect_.contains(x, y)) return -1;
    int row = first_ + (y - rect_.y) / row_h_;
    return row < int(items_.size()) ? row : -1;
}

int ListBox::update(const UiInput& in) {
    hover_ = row_at(in.mouse_x, in.mouse_y);
    if (!items_.empty()) {
        if (in.key(kKeyDown)) set_selected(selected_ + 1);
        if (in.key(kKeyUp)) set_selected(selected_ <= 0 ? 0 : selected_ - 1);
        if (in.key(kKeyNext)) set_selected(selected_ + visible_rows());
        if (in.key(kKeyPrior)) set_selected(selected_ - visible_rows());
    }
    if (in.left_pressed && hover_ >= 0) {
        selected_ = hover_;
        return hover_;
    }
    return -1;
}

void ListBox::draw(Surface& s, const Font& font, const Palette& normal, const Palette& hot) const {
    for (int r = 0; r < visible_rows(); ++r) {
        int i = first_ + r;
        if (i >= int(items_.size())) break;
        Rect row{rect_.x, rect_.y + r * row_h_, rect_.w, row_h_};
        if (i == selected_) shade_rect(s, row, 0xffffff, 40);
        font.draw(s, (i == selected_ || i == hover_) ? hot : normal, row.x + 4,
                  row.y + (row_h_ - font.line_height()) / 2, items_[size_t(i)]);
    }
}

}  // namespace silver::ui
