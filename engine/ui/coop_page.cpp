#include "ui/coop_page.h"

#include <utility>

#include "gfx/surface.h"

namespace silver::ui {

namespace {

constexpr int kScreenW = 640;
constexpr size_t kLongestName = 16, kLongestAddress = 40;
constexpr uint32_t kFieldColor = 0x302010;
enum ButtonId { kNewGame = 1, kSavedGame, kJoin, kOpen, kClose, kBack, kGames };

}  // namespace

CoopPage::CoopPage(const UiAssets& assets, std::vector<Figure> figures)
    : assets_(assets), figures_(std::move(figures)), games_(kGames, Rect{330, 220, 270, 5 * 22}, 22) {
    build();
}

void CoopPage::open(Mode mode, bool hosting) {
    mode_ = mode;
    hosting_ = hosting;
    field_ = Field::None;
    build();
}

void CoopPage::set_player(const std::string& name, int figure) {
    name_ = name;
    figure_ = figure >= 0 && figure < int(figures_.size()) ? figure : 0;
}

void CoopPage::set_games(std::vector<std::string> games) {
    if (games == games_.items()) return;
    const int selected = games_.selected();
    games_.set_items(std::move(games));
    games_.set_selected(selected < 0 ? 0 : selected);
}

Rect CoopPage::name_rect() const {
    return {130, 76, 200, 24};
}

Rect CoopPage::address_rect() const {
    return {330, 364, 270, 24};
}

Rect CoopPage::figure_rect(int i) const {
    return {130 + i * 92, 110, 84, 62};
}

void CoopPage::build() {
    buttons_.clear();
    if (mode_ == Mode::MainMenu) {
        buttons_.emplace_back(kNewGame, Rect{40, 226, 260, 30}, assets_.own(Own::CoopNewGame));
        buttons_.emplace_back(kSavedGame, Rect{40, 262, 260, 30}, assets_.own(Own::CoopSavedGame));
        buttons_.emplace_back(kJoin, Rect{330, 392, 270, 28}, assets_.own(Own::CoopJoin));
    } else {
        buttons_.emplace_back(hosting_ ? kClose : kOpen, Rect{170, 226, 300, 30},
                              assets_.own(hosting_ ? Own::CoopClose : Own::CoopOpen));
    }
    buttons_.emplace_back(kBack, Rect{240, 442, 160, 30}, assets_.strings().get("BACK"));
}

bool CoopPage::type(const UiInput& in, const std::string& typed) {
    if (field_ == Field::None) return false;
    std::string& text = field_ == Field::Name ? name_ : address_;
    const std::string before = text;
    const size_t longest = field_ == Field::Name ? kLongestName : kLongestAddress;
    for (const char c : typed)
        if (uint8_t(c) >= 0x20 && text.size() < longest) text += c;
    if (in.key(kKeyBack) && !text.empty()) text.pop_back();
    return text != before;
}

CoopAction CoopPage::button(int id) const {
    switch (id) {
        case kNewGame:
            return {CoopAction::HostNewGame};
        case kSavedGame:
            return {CoopAction::HostSavedGame};
        case kOpen:
            return {CoopAction::OpenGame};
        case kClose:
            return {CoopAction::CloseGame};
        case kBack:
            return {CoopAction::Back};
        case kJoin:
            if (!address_.empty()) return {CoopAction::JoinAddress};  // typed on purpose, so it goes first
            if (games_.selected() >= 0 && games_.selected() < int(games_.items().size()))
                return {CoopAction::JoinListed, games_.selected()};
            return {};
        default:
            return {};
    }
}

CoopAction CoopPage::update(const UiInput& in, const std::string& typed) {
    if (in.key(kKeyEscape) || in.right_pressed) return {CoopAction::Back};
    bool changed = type(in, typed) && field_ == Field::Name;
    if (in.left_pressed) {
        const bool main = mode_ == Mode::MainMenu;
        field_ = name_rect().contains(in.mouse_x, in.mouse_y)              ? Field::Name
                 : main && address_rect().contains(in.mouse_x, in.mouse_y) ? Field::Address
                                                                           : Field::None;
        for (int i = 0; i < int(figures_.size()); ++i) {
            if (i == figure_ || !figure_rect(i).contains(in.mouse_x, in.mouse_y)) continue;
            figure_ = i;
            changed = true;
        }
    }
    if (mode_ == Mode::MainMenu && field_ == Field::None) games_.update(in);
    int fired = 0;
    for (Button& b : buttons_)
        if (b.update(in)) fired = b.id();
    if (in.key(kKeyReturn) && mode_ == Mode::MainMenu) fired = kJoin;
    if (fired) return button(fired);
    return {changed ? CoopAction::Changed : CoopAction::None};
}

void CoopPage::draw_field(Surface& s, Field field, Own label, const Rect& r, const std::string& text) const {
    const Font& sys = assets_.font("systfont");
    const Palette& normal = assets_.text_palette(TextColor::Grey);
    const Palette& hot = assets_.text_palette(TextColor::Brown);
    if (label != Own::Count) sys.draw(s, normal, r.x - 90, r.y + 6, assets_.own(label));
    shade_rect(s, r, kFieldColor, 160);
    if (field_ == field) frame_rect(s, r, assets_.palette().color(9));
    sys.draw(s, field_ == field ? hot : normal, r.x + 6, r.y + 6, text + (field_ == field ? "_" : ""));
}

void CoopPage::draw(Surface& s) const {
    shade_rect(s, Rect{0, 0, s.width(), s.height()}, 0, 170);
    const Font& big = assets_.font("font");
    const Font& sys = assets_.font("systfont");
    const Palette& normal = assets_.text_palette(TextColor::Grey);
    const Palette& hot = assets_.text_palette(TextColor::Brown);
    const uint32_t frame = assets_.palette().color(9);
    const auto centered = [&](const Font& f, const Palette& p, int x, int w, int y, const std::string& text) {
        f.draw(s, p, x + (w - f.text_width(text)) / 2, y, text);
    };
    centered(big, hot, 0, kScreenW, 30, assets_.own(Own::Coop));
    draw_field(s, Field::Name, Own::CoopName, name_rect(), name_);
    sys.draw(s, normal, 40, figure_rect(0).y + 20, assets_.own(Own::CoopFigure));
    for (int i = 0; i < int(figures_.size()); ++i) {
        const Rect r = figure_rect(i);
        shade_rect(s, r, kFieldColor, 120);
        if (i == figure_) frame_rect(s, r, frame, 2);
        assets_.sprites("c_ports").draw(s, assets_.palette(), figures_[size_t(i)].portrait, r.x + r.w / 2, r.y + 18);
        centered(sys, i == figure_ ? hot : normal, r.x, r.w, r.y + 38, figures_[size_t(i)].name);
    }
    if (mode_ == Mode::MainMenu) {
        centered(big, hot, 40, 260, 188, assets_.own(Own::CoopHost));
        centered(big, hot, 330, 270, 188, assets_.own(Own::CoopJoin));
        frame_rect(s, Rect{326, 216, 278, 5 * 22 + 8}, frame);
        if (games_.items().empty())
            centered(sys, normal, 330, 270, 266, assets_.own(Own::CoopSearching));
        else
            games_.draw(s, sys, normal, hot);
        sys.draw(s, normal, 330, 340, assets_.own(Own::CoopAddress));
        draw_field(s, Field::Address, Own::Count, address_rect(), address_);
    } else if (hosting_) {
        centered(sys, hot, 0, kScreenW, 280, assets_.own(guests_.empty() ? Own::CoopNobody : Own::CoopGuests));
        int y = 304;
        for (const std::string& n : guests_) centered(sys, normal, 0, kScreenW, y, n), y += 22;
    }
    if (!message_.empty()) centered(sys, assets_.text_palette(TextColor::Red), 0, kScreenW, 424, message_);
    for (const Button& b : buttons_) b.draw_text(s, b.id() == kBack ? big : sys, normal, hot);
}

}  // namespace silver::ui
