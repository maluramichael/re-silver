#include "ui/dialog_box.h"

#include <algorithm>
#include <stdexcept>

#include "gfx/surface.h"
#include "ui/hud.h"
#include "ui/small_text.h"
#include "ui/speaker_portraits.h"

namespace silver::ui {

DialogScript build_dialog(const Dialog& d, const std::string& event, const std::string& trigger, size_t topic_index) {
    const DialogEvent* ev = nullptr;
    for (const DialogEvent& e : d.events) {
        if (!equals_nocase(e.name, event)) continue;
        if (!trigger.empty() && !equals_nocase(e.trigger, trigger)) continue;
        ev = &e;
        break;
    }
    if (!ev) throw std::runtime_error("Dialog: Ereignis " + event + (trigger.empty() ? "" : ":" + trigger) + " fehlt");
    if (ev->topics.empty()) throw std::runtime_error("Dialog: Ereignis " + event + " ohne Thema");
    DialogScript out;
    out.event = ev->name;
    out.trigger = ev->trigger;
    out.topic = ev->topics[std::min(topic_index, ev->topics.size() - 1)];
    const DialogTopic* topic = nullptr;
    for (const DialogTopic& t : d.topics)
        if (t.name == out.topic) topic = &t;
    if (!topic) throw std::runtime_error("Dialog: Thema " + out.topic + " fehlt");
    for (const std::string& name : topic->replies) {
        DialogStep st;
        st.name = name;
        const DialogReply* reply = nullptr;
        for (const DialogReply& r : d.replies)
            if (r.name == name) reply = &r;
        if (!reply) {
            st.kind = DialogStep::Action;
        } else {
            st.speaker = reply->character;
            st.text = reply->text;
            st.color_known = parse_text_color(reply->color, &st.color);
            if (!name.empty() && (name[0] == '?' || name[0] == '+' || name[0] == '$')) st.prompt = name[0];
        }
        out.steps.push_back(std::move(st));
    }
    return out;
}

std::vector<std::string> dialog_events(const Dialog& d) {
    std::vector<std::string> out;
    out.reserve(d.events.size());
    for (const DialogEvent& e : d.events) out.push_back(e.name + ":" + e.trigger);
    return out;
}

DialogPanel::DialogPanel(const UiAssets& assets)
    : assets_(assets),
      hint_font_(assets.sprites("systfont"), Font::Charset::Direct, 1, 12),
      box_font_(assets.sprites("font"), Font::Charset::Direct, 1, 12) {
    const SpriteSet& glyphs = box_font_.sheet();
    for (int c = 32; c < 256 && glyphs.valid(c); ++c) box_line_ = std::max(box_line_, glyphs.frame(c).height);
}

void DialogPanel::start(DialogScript script, const std::optional<SpeakerAnchor>& speaker) {
    script_ = std::move(script);
    speaker_ = speaker;
    active_ = true;
    step_ = 0;
    enter_step();
}

void DialogPanel::move_box(const SpeakerAnchor& speaker) {
    if (!active_ || !speaker_ || pending_action_) return;
    speaker_ = speaker;
    place_box(speaker, script_.steps[step_].prompt);
}

const TextPage& DialogPanel::current_page() const {
    static const TextPage empty;
    return page_ < pages_.size() ? pages_[page_] : empty;
}

// Sizes of the original for a line (0x4a2350) and a question (0x4a2430). They depend on the first line of its
// language.txt; the German GOG release has no such file and gets the English size, where a name of two words does not
// fit. Here German texts have the German size (own choice).
void DialogPanel::place_box(const SpeakerAnchor& speaker, char prompt) {
    const bool tall = assets_.lang() == Lang::German;
    int width = 515, height = tall ? 116 : 104;
    box_text_ = {68, tall ? 32 : 26, 432, 66};
    if (prompt == '?' && tall) {
        width = 547, height = 137;
        box_text_ = {68, 26, 432, 91};
    }
    place_ = place_speaker_box(speaker, width, height);
    if (place_.portrait_right) box_text_.x -= 53;
}

void DialogPanel::enter_step() {
    page_ = 0;
    pages_.clear();
    asking_ = false;
    pending_action_ = false;
    if (step_ >= script_.steps.size()) {
        active_ = false;
        return;
    }
    const DialogStep& st = script_.steps[step_];
    if (st.kind == DialogStep::Action) {
        pending_action_ = true;
        return;
    }
    const bool hint = is_hint();
    const Font* font = &assets_.font("font");
    int width = kText.w, max_lines = std::max(1, kText.h / font->line_height());
    if (hint) {
        // Ein Hinweis steht ganz im Kasten oben (Kasten wächst mit); nur ein Gespräch blättert in Seiten zum Textfeld.
        font = &hint_font_, width = kHintText.w, max_lines = kHintMaxLines;
    } else if (speaker_) {
        place_box(*speaker_, st.prompt);
        // The page ends after the line that passes the text field (0x49ee00).
        font = &box_font_, width = box_text_.w, max_lines = box_text_.h / box_line_ + 1;
    }
    for (const TextPage& p : layout_text(*font, st.text, width)) {
        // Seiten, die nicht ins Feld passen, weiter teilen
        for (size_t i = 0; i < p.lines.size(); i += size_t(max_lines)) {
            TextPage part;
            for (size_t k = i; k < p.lines.size() && k < i + size_t(max_lines); ++k) part.lines.push_back(p.lines[k]);
            pages_.push_back(part);
        }
    }
}

DialogAction DialogPanel::advance() {
    DialogAction a;
    if (!active_) return a;
    const DialogStep& st = script_.steps[step_];
    if (st.kind == DialogStep::Action) {
        a.kind = DialogAction::Action;
        a.name = st.name;
        ++step_;
        enter_step();
        return a;
    }
    if (asking_) return a;
    if (page_ + 1 < pages_.size()) {
        ++page_;
        return a;
    }
    if (st.prompt == '?') {
        asking_ = true;
        return a;
    }
    if (st.prompt == '+') a = {DialogAction::ChooseHeroes, st.name};
    if (st.prompt == '$') a = {DialogAction::Trade, st.name};
    ++step_;
    enter_step();
    if (!active_ && a.kind == DialogAction::None) a.kind = DialogAction::Finished;
    return a;
}

DialogAction DialogPanel::answer(bool yes) {
    DialogAction a;
    if (!active_ || !asking_) return a;
    a.kind = DialogAction::Answer;
    a.name = script_.steps[step_].name;
    a.yes = yes;
    ++step_;
    enter_step();
    return a;
}

DialogAction DialogPanel::update(const UiInput& in) {
    if (!active_) return {};
    if (pending_action_) return advance();
    if (asking_) {
        if ((in.left_pressed && yes_rect().contains(in.mouse_x, in.mouse_y)) || in.key(kKeyReturn) || in.key('J') ||
            in.key('Y'))
            return answer(true);
        if ((in.left_pressed && no_rect().contains(in.mouse_x, in.mouse_y)) || in.key(kKeyEscape) || in.key('N'))
            return answer(false);
        return {};
    }
    if (in.left_pressed || in.key(kKeySpace)) return advance();
    return {};
}

bool DialogPanel::is_hint() const {
    return equals_nocase(script_.event, "SYSTEM");
}

std::string DialogPanel::display_name(const std::string& speaker) const {
    auto upper = [](std::string text) {
        for (char& c : text) c = char(upper_1252(uint8_t(c)));
        return text;
    };
    const std::string key = upper(speaker);
    const UiStrings& t = assets_.strings();
    return t.has(key) ? upper(t.get(key)) : key;
}

std::string DialogPanel::shown_name(const DialogStep& st) const {
    return display_name(st.look ? st.look->name : st.speaker);
}

namespace {

int shown_portrait(const DialogStep& st) {
    return st.look && st.look->portrait >= 0 ? st.look->portrait : speaker_portrait(st.speaker);
}

// Kasten mit Rand von einem Pixel und Ecken von etwa 6 Pixeln Radius (Exe 0x4d9760).
void rounded_box(Surface& s, const Rect& r, uint32_t fill, uint32_t edge) {
    static constexpr int kInset[] = {4, 2, 1, 1};
    const auto inset = [&](int row) {
        const int d = std::min(row, r.h - 1 - row);
        return d >= 0 && d < 4 ? kInset[d] : 0;
    };
    for (int row = 0; row < r.h; ++row) {
        const int in = inset(row);
        shade_rect(s, {r.x + in, r.y + row, r.w - 2 * in, 1}, edge, 256);
        if (row == 0 || row == r.h - 1) continue;
        const int inner = std::max({in + 1, inset(row - 1), inset(row + 1)});
        shade_rect(s, {r.x + inner, r.y + row, r.w - 2 * inner, 1}, fill, 256);
    }
}

// Fill of the box: the colour of the ENG as a palette index. The original turns palette index 6 into the ramp of the
// colour (0x4a27c0, 0x49e760, 0x4d9760); a room without pure white gives the next index at most.
int box_fill(TextColor color) {
    switch (color) {
        case TextColor::Red:
            return 21;
        case TextColor::Brown:
            return 40;
        case TextColor::Green:
            return 67;
        case TextColor::Blue1:
            return 78;
        case TextColor::Blue2:
            return 90;
        case TextColor::Purple1:
            return 101;
        case TextColor::Purple2:
            return 113;
        default:
            return 5;
    }
}

constexpr int kYesGlyph = 4, kNoGlyph = 3;  // green tick and red cross in font.spr

}  // namespace

// Yes and no keep away from a portrait on the right (0x4d92d0).
int DialogPanel::answer_x(int from_right) const {
    return place_.box.right() - from_right - (place_.portrait_right ? 56 : 0);
}

Rect DialogPanel::yes_rect() const {
    if (!speaker_) return {kBox.right() - 96, kBox.bottom() - 34, 36, 30};
    return box_font_.sheet().bounds(kYesGlyph, answer_x(16), place_.box.bottom() - 15);
}

Rect DialogPanel::no_rect() const {
    if (!speaker_) return {kBox.right() - 52, kBox.bottom() - 34, 36, 30};
    return box_font_.sheet().bounds(kNoGlyph, answer_x(38), place_.box.bottom() - 15);
}

// Portrait without a frame and the name below it (silver.exe 0x504a00). A speaker without a portrait gets the back of a
// card in the silver frame, and the name moves up.
void DialogPanel::draw_popup(Surface& s, const DialogStep& st, int y) const {
    if (st.speaker.empty()) return;
    const Palette& pal = assets_.palette();
    const int portrait = shown_portrait(st);
    const SpriteSet& ports = assets_.sprites("bigports");
    int name_y = y + 44;
    if (portrait > 0 && ports.valid(portrait)) {
        ports.draw(s, pal, portrait, kPopupX, y + 8);
    } else {
        const SpriteSet& cards = assets_.sprites("c_cards");
        cards.draw(s, pal, 5, kPopupX, y);
        cards.draw(s, pal, 0, kPopupX, y);
        name_y = y + 26;
    }
    SmallText(s, assets_).draw_centered_words(kPopupX, name_y, shown_name(st));
}

void DialogPanel::draw(Surface& s, Subtitles subtitles, int popup_y) const {
    if (!active_ || pending_action_) return;
    const DialogStep& st = script_.steps[step_];
    if (is_hint()) {
        const int lines = int(current_page().lines.size());
        const Rect box{kHint.x, kHint.y, kHint.w, std::max(kHint.h, lines * kHintLine + 16)};
        rounded_box(s, box, 0x13132f, 0xd7d7d7);  // Palette 76 und 15 aus fixed.pal
        int y = box.y + (box.h - lines * kHintLine) / 2;
        for (const std::string& line : current_page().lines) {
            hint_font_.draw(s, assets_.text_palette(TextColor::Grey), kHintText.x, y, line);
            y += kHintLine;
        }
        return;
    }
    if (subtitles == Subtitles::Show && speaker_) return draw_speaker_box(s, st);
    draw_popup(s, st, popup_y);
    if (subtitles == Subtitles::Show) draw_bottom_field(s, st);
}

void DialogPanel::draw_answers(Surface& s) const {
    const Rect yes = yes_rect(), no = no_rect();
    const Font& font = assets_.font("font");
    font.draw_glyph(s, assets_.palette(), kYesGlyph, yes.x + yes.w / 2, yes.y + yes.h / 2);
    font.draw_glyph(s, assets_.palette(), kNoGlyph, no.x + no.w / 2, no.y + no.h / 2);
}

void DialogPanel::draw_speaker_box(Surface& s, const DialogStep& st) const {
    const Palette& pal = assets_.palette();
    const Rect& box = place_.box;
    // Questions, companions and trade have the blue of the hints (0x4a2430).
    rounded_box(s, box, pal.color(uint8_t(st.prompt ? 76 : box_fill(st.color))), pal.color(15));

    // Portrait in its frame, below it the name (0x4d9a40). A speaker without a portrait has the empty frame.
    const SpriteSet& ports = assets_.sprites("bigports");
    const int x = place_.portrait_right ? box.right() - 34 : box.x + 32, y = box.y + 44;
    const int portrait = shown_portrait(st);
    if (portrait > 0 && ports.valid(portrait)) ports.draw(s, pal, portrait, x, y);
    ports.draw(s, pal, 0, x, y);
    SmallText(s, assets_).draw_centered_words(x, y + 46, shown_name(st));

    // The lines stand in the middle of the text field (0x49ee00).
    const std::vector<std::string>& lines = current_page().lines;
    int baseline = box.y + box_text_.y + (box_text_.h - box_line_ / 2 - (int(lines.size()) - 1) * box_line_) / 2;
    for (const std::string& line : lines) {
        box_font_.draw(s, assets_.text_palette(TextColor::Grey), box.x + box_text_.x, baseline - box_font_.ascent(),
                       line);
        baseline += box_line_;
    }
    if (asking_)
        draw_answers(s);
    else  // end of the text or another page (0x4d9260)
        box_font_.draw_glyph(s, pal, page_ + 1 < pages_.size() ? 2 : 1, box.right() - 10, box.bottom() - 9);
}

void DialogPanel::draw_bottom_field(Surface& s, const DialogStep& st) const {
    const Palette& pal = assets_.palette();
    const Font& font = assets_.font("font");
    shade_rect(s, kBox, 0x000000, 170);
    frame_rect(s, kBox, pal.color(5), 1);
    const Palette& tp = assets_.text_palette(st.color);
    int y = kText.y;
    for (const std::string& line : current_page().lines) {
        font.draw(s, tp, kText.x, y, line);
        y += font.line_height();
    }
    if (asking_)
        draw_answers(s);
    else if (page_ + 1 < pages_.size() || step_ + 1 < script_.steps.size())
        // Weiter-Zeichen: Pfeil nach unten aus font.spr (Bild 8, vermutet für Blättern)
        font.draw_glyph(s, pal, 8, kBox.right() - 16, kBox.bottom() - 16);
}

}  // namespace silver::ui
