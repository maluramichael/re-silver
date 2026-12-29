#include "ui/game_menu.h"

#include <cstdio>

#include "gfx/surface.h"

namespace silver::ui {

namespace {

constexpr int kScreenW = 640;

enum ButtonId { kContinue = 1, kSave, kLoad, kCoop, kOptions, kMain, kQuit, kYes, kNo, kAction, kBack };

void draw_centered(Surface& s, const Font& f, const Palette& p, int y, const std::string& text) {
    f.draw(s, p, (kScreenW - f.text_width(text)) / 2, y, text);
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------
// Spielmenü

GameMenu::GameMenu(const UiAssets& assets) : assets_(assets) {
    build();
}

void GameMenu::open(Mode m, bool can_save, bool may_load) {
    mode_ = m;
    can_save_ = can_save;
    may_load_ = may_load;
    confirm_ = GameMenuAction::None;
    build();
}

void GameMenu::build() {
    const UiStrings& t = assets_.strings();
    buttons_.clear();
    if (confirm_ != GameMenuAction::None) {
        buttons_.emplace_back(kYes, Rect{190, 260, 120, 30}, t.get("YES"));
        buttons_.emplace_back(kNo, Rect{330, 260, 120, 30}, t.get("NO"));
        return;
    }
    auto column = [&](int y, std::initializer_list<std::pair<int, const char*>> items) {
        for (const auto& it : items) {
            buttons_.emplace_back(it.first, Rect{190, y, 260, 32}, t.get(it.second));
            y += 38;
        }
    };
    if (mode_ == Mode::Pause) {
        column(120, {{kContinue, "CONTINUE"},
                     {kSave, "SAVE"},
                     {kLoad, "LOAD"},
                     {kCoop, ""},
                     {kOptions, "OPTIONS"},
                     {kMain, "MAIN"},
                     {kQuit, "QUIT"}});
        buttons_[1].set_enabled(can_save_);
        buttons_[2].set_enabled(may_load_);
        buttons_[3].set_enabled(may_load_);
        buttons_[3].set_label(assets_.own(Own::Coop));
    } else {
        column(230, {{kLoad, "LOAD"}, {kMain, "MAIN"}, {kQuit, "QUIT"}});
    }
}

GameMenuAction GameMenu::update(const UiInput& in) {
    GameMenuAction act;
    const bool back = in.key(kKeyEscape) || in.right_pressed;
    if (confirm_ != GameMenuAction::None) {
        int fired = 0;
        for (Button& b : buttons_)
            if (b.update(in)) fired = b.id();
        if (fired == kYes) act.kind = confirm_;
        if (fired == kYes || fired == kNo || back) {
            confirm_ = GameMenuAction::None;
            build();
        }
        return act;
    }
    if (back && mode_ == Mode::Pause) {
        act.kind = GameMenuAction::Resume;
        return act;
    }
    int fired = 0;
    for (Button& b : buttons_)
        if (b.enabled() && b.update(in)) fired = b.id();
    switch (fired) {
        case kContinue:
            act.kind = GameMenuAction::Resume;
            break;
        case kSave:
            act.kind = GameMenuAction::Save;
            break;
        case kLoad:
            act.kind = GameMenuAction::Load;
            break;
        case kCoop:
            act.kind = GameMenuAction::Coop;
            break;
        case kOptions:
            act.kind = GameMenuAction::Options;
            break;
        case kMain:
        case kQuit:
            confirm_ = fired == kMain ? GameMenuAction::MainMenu : GameMenuAction::Quit;
            build();
            break;
        default:
            break;
    }
    return act;
}

void GameMenu::draw(Surface& s) const {
    shade_rect(s, Rect{0, 0, s.width(), s.height()}, 0, 150);
    const Font& big = assets_.font("font");
    const Palette& normal = assets_.text_palette(TextColor::Grey);
    const Palette& hot = assets_.text_palette(TextColor::Brown);
    const UiStrings& t = assets_.strings();
    if (confirm_ != GameMenuAction::None) {
        draw_centered(s, big, assets_.text_palette(TextColor::Brown), 200, t.get("SURE"));
    } else if (mode_ == Mode::GameOver) {
        draw_centered(s, big, assets_.text_palette(TextColor::Red), 160, t.get("GAME_O"));
    } else {
        shade_rect(s, Rect{170, 105, 300, 7 * 38 + 22}, 0x101018, 170);
        frame_rect(s, Rect{170, 105, 300, 7 * 38 + 22}, assets_.palette().color(9));
    }
    for (const Button& b : buttons_)
        b.draw_text(s, big, b.enabled() ? normal : assets_.text_palette(TextColor::Purple1), hot);
}

// ---------------------------------------------------------------------------------------------------------
// Speichern und Laden

SaveLoadPage::SaveLoadPage(const UiAssets& assets) : assets_(assets) {
    build();
}

void SaveLoadPage::open(Mode m, std::vector<SaveSlotView> slots, int sel) {
    mode_ = m;
    slots_ = std::move(slots);
    confirm_ = Confirm::None;
    editing_ = false;
    name_.clear();
    message_.clear();
    build();
    if (sel < 0) {
        // Laden: der jüngste belegte Platz ist nicht bekannt, also der erste belegte; Speichern: erster freier.
        for (size_t i = 0; i < slots_.size() && sel < 0; ++i)
            if (m == Mode::Load ? (slots_[i].used && !slots_[i].broken) : !slots_[i].used) sel = int(i);
    }
    if (sel >= 0) select(sel);
}

void SaveLoadPage::set_slots(std::vector<SaveSlotView> slots) {
    const int sel = list_.selected();
    slots_ = std::move(slots);
    build();
    list_.set_selected(sel);
}

void SaveLoadPage::build() {
    const UiStrings& t = assets_.strings();
    std::vector<std::string> items;
    for (size_t i = 0; i < slots_.size(); ++i) {
        char num[8];
        std::snprintf(num, sizeof(num), "%02d  ", int(i + 1));
        const SaveSlotView& v = slots_[i];
        items.push_back(std::string(num) + (!v.used ? t.get("EMPTY") : v.broken ? assets_.own(Own::Damaged) : v.name));
    }
    const int sel = list_.selected();
    list_ = ListBox(1, Rect{40, 92, 330, 13 * 22}, 22);
    list_.set_items(items);
    if (sel >= 0) list_.set_selected(sel);
    buttons_.clear();
    buttons_.emplace_back(kAction, Rect{150, 436, 160, 30}, t.get(mode_ == Mode::Save ? "SAVE" : "LOAD"));
    buttons_.emplace_back(kBack, Rect{330, 436, 160, 30}, t.get("BACK"));
    confirm_buttons_.clear();
    confirm_buttons_.emplace_back(kYes, Rect{190, 290, 120, 30}, t.get("YES"));
    confirm_buttons_.emplace_back(kNo, Rect{330, 290, 120, 30}, t.get("NO"));
}

void SaveLoadPage::select(int slot) {
    if (slot < 0 || slot >= int(slots_.size())) return;
    list_.set_selected(slot);
    message_.clear();
    if (mode_ == Mode::Save) {
        editing_ = true;
        name_ = slots_[size_t(slot)].used && !slots_[size_t(slot)].broken ? slots_[size_t(slot)].name : default_name_;
    }
}

SavePageAction SaveLoadPage::confirm_action() {
    SavePageAction a;
    const int sel = list_.selected();
    if (sel < 0 || sel >= int(slots_.size())) return a;
    if (name_.empty())
        name_ = default_name_.empty() ? assets_.own(Own::SaveName) + std::to_string(sel + 1) : default_name_;
    if (slots_[size_t(sel)].used) {
        confirm_ = Confirm::Replace;
        return a;
    }
    a.kind = SavePageAction::Save;
    a.slot = sel;
    a.name = name_;
    return a;
}

SavePageAction SaveLoadPage::update(const UiInput& in, const std::string& typed) {
    SavePageAction act;
    const bool back = in.key(kKeyEscape) || in.right_pressed;
    const int sel = list_.selected();
    if (confirm_ != Confirm::None) {
        int fired = 0;
        for (Button& b : confirm_buttons_)
            if (b.update(in)) fired = b.id();
        if (in.key(kKeyReturn)) fired = kYes;
        if (fired == kYes) {
            act.kind = confirm_ == Confirm::Replace ? SavePageAction::Save : SavePageAction::Delete;
            act.slot = sel;
            act.name = name_;
            if (act.kind == SavePageAction::Delete) editing_ = false;
        }
        if (fired == kYes || fired == kNo || back) confirm_ = Confirm::None;
        return act;
    }
    if (back) {
        act.kind = SavePageAction::Back;
        return act;
    }
    const int clicked = list_.update(in);
    if (clicked >= 0 || list_.selected() != sel) select(list_.selected());
    if (editing_) {
        for (char c : typed)
            if (uint8_t(c) >= 0x20 && name_.size() < 32) name_ += c;
        if (in.key(kKeyBack) && !name_.empty()) name_.pop_back();
    }
    int fired = 0;
    for (Button& b : buttons_)
        if (b.update(in)) fired = b.id();
    if (in.key(kKeyReturn)) fired = kAction;
    const int cur = list_.selected();
    const bool cur_used = cur >= 0 && cur < int(slots_.size()) && slots_[size_t(cur)].used;
    if (fired == kBack) {
        act.kind = SavePageAction::Back;
    } else if (fired == kAction) {
        if (mode_ == Mode::Save) {
            act = confirm_action();
        } else if (cur_used && !slots_[size_t(cur)].broken) {
            act.kind = SavePageAction::Load;
            act.slot = cur;
        }
    } else if (in.key(kKeyDelete) && cur_used) {
        confirm_ = Confirm::Delete;
    }
    return act;
}

void SaveLoadPage::draw(Surface& s) const {
    shade_rect(s, Rect{0, 0, s.width(), s.height()}, 0, 170);
    const UiStrings& t = assets_.strings();
    const Font& big = assets_.font("font");
    const Font& sys = assets_.font("systfont");
    const Palette& normal = assets_.text_palette(TextColor::Grey);
    const Palette& hot = assets_.text_palette(TextColor::Brown);
    const uint32_t frame = assets_.palette().color(9);
    draw_centered(s, big, hot, 40, t.get(mode_ == Mode::Save ? "SAVE" : "LOAD"));

    const Rect lr = list_.rect();
    frame_rect(s, Rect{lr.x - 4, lr.y - 4, lr.w + 8, lr.h + 8}, frame);
    list_.draw(s, sys, normal, hot);
    // Rollbalken: welcher Teil der Liste sichtbar ist.
    if (int(list_.items().size()) > list_.visible_rows() && !list_.items().empty()) {
        const int n = int(list_.items().size());
        const int y0 = lr.y + lr.h * list_.first() / n, h = lr.h * list_.visible_rows() / n;
        s.fill_rect(lr.x + lr.w + 6, y0, 3, h, frame);
    }

    // Vorschau und Angaben zum gewählten Platz.
    const Rect pr{420, 92, 160, 120};
    frame_rect(s, Rect{pr.x - 2, pr.y - 2, pr.w + 4, pr.h + 4}, frame);
    const int sel = list_.selected();
    const SaveSlotView* v = sel >= 0 && sel < int(slots_.size()) ? &slots_[size_t(sel)] : nullptr;
    if (v && v->used && v->preview_w > 0 && v->preview.size() == size_t(v->preview_w) * v->preview_h) {
        for (int y = 0; y < pr.h && y < v->preview_h; ++y)
            for (int x = 0; x < pr.w && x < v->preview_w; ++x) {
                const int sx = pr.x + x, sy = pr.y + y;
                if (sx >= 0 && sy >= 0 && sx < s.width() && sy < s.height())
                    s.pixels()[size_t(sy) * s.width() + sx] = v->preview[size_t(y) * v->preview_w + x];
            }
    } else {
        s.fill_rect(pr.x, pr.y, pr.w, pr.h, 0x101010);
        const std::string e = t.get("EMPTY");
        sys.draw(s, normal, pr.x + (pr.w - sys.text_width(e)) / 2, pr.y + pr.h / 2 - 6, e);
    }
    if (v && v->used) {
        int y = pr.y + pr.h + 14;
        auto line = [&](const std::string& text, const Palette& p) {
            sys.draw(s, p, pr.x - 10, y, text);
            y += sys.line_height() + 6;
        };
        if (v->broken) {
            line(assets_.own(Own::DamagedFile), assets_.text_palette(TextColor::Red));
        } else {
            line(v->name, hot);
            line(v->place, normal);
            line(v->date, normal);
            line(assets_.own(Own::PlayTime) + v->play_time, normal);
        }
    }

    // Namenseingabe oder Meldung.
    if (editing_) {
        sys.draw(s, normal, lr.x, lr.y + lr.h + 12, "Name: " + name_ + "_");
    } else if (!message_.empty()) {
        sys.draw(s, assets_.text_palette(TextColor::Red), lr.x, lr.y + lr.h + 12, message_);
    }

    if (confirm_ != Confirm::None) {
        shade_rect(s, Rect{120, 230, 400, 110}, 0, 220);
        frame_rect(s, Rect{120, 230, 400, 110}, frame);
        draw_centered(s, sys, hot, 250, t.get(confirm_ == Confirm::Replace ? "REPLACE" : "SURE"));
        for (const Button& b : confirm_buttons_) b.draw_text(s, big, normal, hot);
        return;
    }
    for (const Button& b : buttons_) b.draw_text(s, big, normal, hot);
}

}  // namespace silver::ui
