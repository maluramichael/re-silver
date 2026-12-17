#include "ui/dialog_box.h"

#include <algorithm>
#include <stdexcept>

#include "gfx/surface.h"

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
    : assets_(assets), hint_font_(assets.sprites("systfont"), Font::Charset::Direct, 1, 12) {
    // Porträts in bigports.spr nach Ansicht der Bilder gewählt (vermutet, docs/module-oberflaeche.md). Weder
    // charstat.sct (Felder, handle_names_p) noch die Kürzelliste nennen eine Bildnummer; die Zuordnung des Originals
    // ist offen. DAVID 1: blonder Held wie auf der Packung. GRANDAD 14: graues Haar, grauer Bart wie das Modell
    // chars/grandad. JENNIFER 6: die einzige junge Frau mit dunklem Haar (Modell chars/jennifer: dunkelbraun).
    set_portrait("DAVID", 1);
    set_portrait("GRANDAD", 14);
    set_portrait("JENNIFER", 6);
}

void DialogPanel::set_portrait(const std::string& speaker, int frame) {
    for (auto& p : portraits_)
        if (p.first == speaker) {
            p.second = frame;
            return;
        }
    portraits_.emplace_back(speaker, frame);
}

void DialogPanel::start(DialogScript script) {
    script_ = std::move(script);
    active_ = true;
    step_ = 0;
    enter_step();
}

const TextPage& DialogPanel::current_page() const {
    static const TextPage empty;
    return page_ < pages_.size() ? pages_[page_] : empty;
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
    const Font& font = assets_.font("font");
    const bool hint = is_hint();
    // Ein Hinweis steht ganz im Kasten oben (Kasten wächst mit); nur ein Gespräch blättert in Seiten zum Textfeld.
    const int max_lines = hint ? kHintMaxLines : std::max(1, kText.h / font.line_height());
    for (const TextPage& p : layout_text(hint ? hint_font_ : font, st.text, hint ? kHintText.w : kText.w)) {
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
    auto upper = [](const std::string& text) {
        std::string out;
        for (const char ch : text) {
            const unsigned char c = static_cast<unsigned char>(ch);
            if (c == 0xdf)
                out += "SS";
            else  // a bis z und die Kleinbuchstaben mit Zeichen (0xe0 bis 0xfe ohne 0xf7) liegen 32 über den großen
                out += char((c >= 'a' && c <= 'z') || (c >= 0xe0 && c <= 0xfe && c != 0xf7) ? c - 32 : c);
        }
        return out;
    };
    const std::string key = upper(speaker);
    const UiStrings& t = assets_.strings();
    return t.has(key) ? upper(t.get(key)) : key;
}

namespace {

// Kasten mit Rand von einem Pixel und Ecken von etwa 6 Pixeln Radius (Exe 0x4d9760).
void hint_box(Surface& s, const Rect& r, uint32_t fill, uint32_t edge) {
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

}  // namespace

void DialogPanel::draw(Surface& s, Subtitles subtitles) const {
    if (!active_ || pending_action_) return;
    const DialogStep& st = script_.steps[step_];
    const Palette& pal = assets_.palette();
    const Font& font = assets_.font("font");
    if (is_hint()) {
        const int lines = int(current_page().lines.size());
        const Rect box{kHint.x, kHint.y, kHint.w, std::max(kHint.h, lines * kHintLine + 16)};
        hint_box(s, box, 0x13132f, 0xd7d7d7);  // Palette 76 und 15 aus fixed.pal
        int y = box.y + (box.h - lines * kHintLine) / 2;
        for (const std::string& line : current_page().lines) {
            hint_font_.draw(s, assets_.text_palette(TextColor::Grey), kHintText.x, y, line);
            y += kHintLine;
        }
        return;
    }
    int portrait = -1;
    for (const auto& p : portraits_)
        if (equals_nocase(p.first, st.speaker)) portrait = p.second;
    const SpriteSet& ports = assets_.sprites("bigports");
    if (portrait > 0 && ports.valid(portrait)) {
        ports.draw(s, pal, portrait, kPortraitX, kPortraitY);
        ports.draw(s, pal, 0, kPortraitX, kPortraitY);  // Rahmen (Bild 0, 52x80)
        const std::string name = display_name(st.speaker);
        const Font& small = assets_.font("smalfont");  // Pixel-Versalien wie im Original
        const int w = small.text_width(name);
        small.draw(s, assets_.text_palette(TextColor::Grey), std::min(kPortraitX - w / 2, 636 - w), kPortraitY + 44,
                   name);
    }
    if (subtitles == Subtitles::Hide) return;
    shade_rect(s, kBox, 0x000000, 170);
    frame_rect(s, kBox, pal.color(5), 1);
    const Palette& tp = assets_.text_palette(st.color);
    int y = kText.y;
    for (const std::string& line : current_page().lines) {
        font.draw(s, tp, kText.x, y, line);
        y += font.line_height();
    }
    if (asking_) {
        const Rect yr = yes_rect(), nr = no_rect();
        font.draw_glyph(s, pal, 4, yr.x + yr.w / 2, yr.y + yr.h / 2);  // grüner Haken
        font.draw_glyph(s, pal, 3, nr.x + nr.w / 2, nr.y + nr.h / 2);  // rotes Kreuz
    } else if (page_ + 1 < pages_.size() || step_ + 1 < script_.steps.size()) {
        // Weiter-Zeichen: Pfeil nach unten aus font.spr (Bild 8, vermutet für Blättern)
        font.draw_glyph(s, pal, 8, kBox.right() - 16, kBox.bottom() - 16);
    }
}

}  // namespace silver::ui
