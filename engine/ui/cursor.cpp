#include "ui/cursor.h"

namespace silver::ui {

MouseCursor::MouseCursor(const SpriteSet& mouse) : mouse_(mouse) {
    if (!mouse_.sheet().anims.empty()) anim_ = SpriteAnimPlayer(mouse_.sheet().anims[0], mouse_.size());
}

void MouseCursor::set_kind(int kind) {
    if (kind == kind_) return;
    kind_ = kind;
    anim_start_ = -1;
}

int MouseCursor::frame() const {
    if (kind_ == Animated) return anim_.frame();
    return mouse_.valid(kind_) ? kind_ : 0;
}

void MouseCursor::update(double seconds) {
    if (kind_ != Animated) return;
    if (anim_start_ < 0) anim_start_ = seconds;
    anim_.set_time(seconds - anim_start_);
}

void MouseCursor::draw(Surface& s, const Palette& pal, int x, int y) const { mouse_.draw(s, pal, frame(), x, y); }

}  // namespace silver::ui
