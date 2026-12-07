#include "ui/cursor.h"

namespace silver::ui {

MouseCursor::MouseCursor(const SpriteSet& mouse) : mouse_(mouse) {
    if (!mouse_.sheet().anims.empty()) anim_ = SpriteAnimPlayer(mouse_.sheet().anims[0], mouse_.size());
}

int MouseCursor::frame() const {
    if (kind_ == Animated) return anim_.frame();
    return mouse_.valid(kind_) ? kind_ : 0;
}

void MouseCursor::update(double seconds) {
    if (kind_ == Animated) anim_.set_time(seconds);
}

void MouseCursor::draw(Surface& s, const Palette& pal, int x, int y) const {
    mouse_.draw(s, pal, frame(), x, y);
}

}  // namespace silver::ui
