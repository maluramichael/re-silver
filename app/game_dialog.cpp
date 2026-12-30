#include "game_dialog.h"

#include <algorithm>

#include "game/dialog_codes.h"
#include "game/dialog_runner.h"
#include "game/dialog_speaker.h"
#include "game/game_session.h"
#include "gfx/surface.h"
#include "ui/sprite_set.h"

namespace silver {

using namespace silver::game;

namespace {

// Porträt in c_ports.spr nach dem Dialogkürzel der Figur, nach Ansicht der Bilder gewählt (vermutet): 0 Mann mit
// Hut (Cagen), 1 grüne Haare (Chiaro), 2 blond (David), 3 rote Haare (Vivienne), 4 Glatze (Jug), 5 Frau mit grünen
// Augen (Sekune, passt zu bigports 11). Dieselbe Zuordnung für die Leiste: ui::hero_portrait (engine/ui/hud.h).
int small_portrait(const std::string& code) {
    if (code == "CAG") return 0;
    if (code == "CHI") return 1;
    if (code == "DVD") return 2;
    if (code == "VIV") return 3;
    if (code == "JUG") return 4;
    if (code == "SEK") return 5;
    return -1;
}

std::string code_of(const GameSession& g, int32_t h) {
    const Actor* a = g.actor(h);
    if (!a) return std::string();
    return g.dialog().codes().code_for(dialog_name_for(a->id, a->set ? a->set->folder : std::string()));
}

}  // namespace

GameDialogView::GameDialogView(const ui::UiAssets& assets) : assets_(assets), panel_(assets) {}

ui::Rect GameDialogView::portrait_rect(size_t i) const {
    return {kPicker.x + 24 + int(i) * 64, kPicker.y + 40, 44, 56};
}

void GameDialogView::sync(const GameSession& g) {
    const DialogRunner& d = g.dialog();
    if (d.serial() == serial_) return;
    serial_ = d.serial();
    const ui::DialogStep* line = d.line();
    if (!line) return;
    // Das Fenster zeigt genau die aktuelle Zeile; die Logik bestimmt, welche das ist.
    ui::DialogScript one;
    one.event = d.script().event;
    one.trigger = d.script().trigger;
    one.topic = d.script().topic;
    one.steps.push_back(*line);
    one.steps.back().look = speaker_look(g, line->speaker);
    const bool talking = d.phase() == DialogPhase::Line || d.phase() == DialogPhase::Question;
    ui::SpeakerAnchor speaker;
    if (at_speaker_ && talking && speaker_anchor(g, line->speaker, speaker))
        panel_.start(one, speaker);
    else
        panel_.start(one);
    if (d.phase() == DialogPhase::Question)
        for (int guard = 0; guard < 64 && panel_.active() && !panel_.asking(); ++guard) panel_.advance();
    if (d.phase() == DialogPhase::ChooseHeroes) {
        // Vorauswahl: wer schon in der Gruppe ist.
        picked_.clear();
        for (int32_t h : d.hero_candidates())
            for (const PartyMember& m : g.party())
                if (m.handle == h) picked_.push_back(h);
    }
    if (d.phase() != DialogPhase::Line && d.phase() != DialogPhase::Question)
        for (int guard = 0; guard < 64 && panel_.page() + 1 < panel_.page_count(); ++guard) panel_.advance();
}

// The original places the box once (silver.exe 0x4a2c10). Our camera still glides for up to a second when a line
// begins, so the box would end up on top of the speaker.
void GameDialogView::follow_camera(const GameSession& g) {
    if (scroll_x_ == g.scroll_x() && scroll_y_ == g.scroll_y()) return;
    scroll_x_ = g.scroll_x(), scroll_y_ = g.scroll_y();
    ui::SpeakerAnchor speaker;
    const ui::DialogStep* line = g.dialog().line();
    if (line && speaker_anchor(g, line->speaker, speaker)) panel_.move_box(speaker);
}

bool GameDialogView::update(const ui::UiInput& in, const GameSession& g, std::vector<Command>& out) {
    sync(g);
    follow_camera(g);
    const DialogRunner& d = g.dialog();
    if (!d.blocks_input()) return false;
    switch (d.phase()) {
        case DialogPhase::Line:
        case DialogPhase::Question: {
            // Seiten einer gesprochenen Zeile nach Sprechzeit (Anteil der Seiten, nie über die letzte hinaus).
            if (d.phase() == DialogPhase::Line && d.speech_ticks() > 0 && panel_.active() && panel_.page_count() > 1) {
                const double frac = double(g.ticks() - d.line_start()) / double(d.speech_ticks());
                size_t want = size_t(std::max(0.0, frac) * double(panel_.page_count()));
                want = std::min(want, panel_.page_count() - 1);
                for (int guard = 0; guard < 64 && panel_.page() < want; ++guard) panel_.advance();
            }
            const ui::DialogAction a = panel_.update(in);
            if (a.kind == ui::DialogAction::Answer)
                out.push_back(Command::dialog_answer(a.yes));
            else if (a.kind == ui::DialogAction::Finished || a.kind == ui::DialogAction::ChooseHeroes ||
                     a.kind == ui::DialogAction::Trade)
                out.push_back(Command::simple(Command::Kind::DialogNext));
            else if (d.phase() == DialogPhase::Line && panel_.asking())
                out.push_back(Command::simple(Command::Kind::DialogNext));  // '?': letzte Seite gelesen, Frage zeigen
            return true;
        }
        case DialogPhase::ChooseHeroes: {
            const std::vector<int32_t>& cand = d.hero_candidates();
            if (in.left_pressed) {
                for (size_t i = 0; i < cand.size(); ++i) {
                    if (!portrait_rect(i).contains(in.mouse_x, in.mouse_y)) continue;
                    auto it = std::find(picked_.begin(), picked_.end(), cand[i]);
                    if (it != picked_.end())
                        picked_.erase(it);
                    else if (picked_.size() + 1 < g.party_limit())
                        picked_.push_back(cand[i]);  // Original: David und höchstens zwei (Handbuch S. 15)
                }
            }
            if ((in.left_pressed && tick_rect().contains(in.mouse_x, in.mouse_y)) || in.key(ui::kKeyReturn))
                out.push_back(Command::dialog_heroes(picked_));
            return true;
        }
        case DialogPhase::Trade:
            return false;  // the trade window of GameItemsUi takes this input
        default:
            return true;
    }
}

bool GameDialogView::shows_text(const GameSession& g) const {
    const DialogRunner& d = g.dialog();
    // Immer Text: Hinweise und Zeilen mit Ja/Nein, Gefährtenwahl oder Händler dahinter (Exe: $+?).
    return subtitles_ || d.phase() != DialogPhase::Line || d.speech_ticks() <= 0 || d.hint() ||
           (d.line() && d.line()->prompt);
}

void GameDialogView::draw(Surface& s, const GameSession& g) const {
    const DialogRunner& d = g.dialog();
    // No box over the trade window.
    if ((!d.blocks_input() && !d.hint()) || !d.line() || d.phase() == DialogPhase::Trade) return;
    const bool outro = g.vars().global(GameVars::kOutroActive) != 0;
    panel_.draw(s, shows_text(g) ? ui::DialogPanel::Subtitles::Show : ui::DialogPanel::Subtitles::Hide,
                outro ? ui::DialogPanel::kPopupOutroY : ui::DialogPanel::kPopupY);
    if (d.phase() != DialogPhase::ChooseHeroes) return;

    const Palette& pal = assets_.palette();
    const ui::Font& font = assets_.font("font");
    const Palette& text = assets_.text_palette(ui::TextColor::Grey);
    ui::shade_rect(s, kPicker, 0x000000, 190);
    ui::frame_rect(s, kPicker, pal.color(5), 1);
    font.draw(s, text, kPicker.x + 16, kPicker.y + 12, assets_.own(ui::Own::Companions));
    const ui::SpriteSet& ports = assets_.sprites("c_ports");
    const std::vector<int32_t>& cand = d.hero_candidates();
    for (size_t i = 0; i < cand.size(); ++i) {
        const ui::Rect r = portrait_rect(i);
        const std::string code = code_of(g, cand[i]);
        const int frame = small_portrait(code);
        if (frame >= 0 && ports.valid(frame))
            ports.draw_at_corner(s, pal, frame, r.x + 11, r.y);
        else
            ui::frame_rect(s, {r.x + 11, r.y, 22, 30}, pal.color(5), 1);
        const std::string name = d.codes().name_for(code);
        // Ab vier Kandidaten stehen die Namen versetzt, sonst laufen sie ineinander (Plätze 64 Pixel).
        const int name_y = r.y + 34 + (cand.size() > 3 && i % 2 ? 16 : 0);
        font.draw(s, text, r.x + r.w / 2 - font.text_width(name) / 2, name_y, name);
        // Rotes Kreuz über nicht gewählten Helden (Handbuch S. 15: "the red cross will disappear").
        if (std::find(picked_.begin(), picked_.end(), cand[i]) == picked_.end())
            font.draw_glyph(s, pal, 3, r.x + 22, r.y + 15);
    }
    if (cand.empty()) font.draw(s, text, kPicker.x + 16, kPicker.y + 50, assets_.own(ui::Own::NoCompanions));
    font.draw_glyph(s, pal, 4, tick_rect().x + tick_rect().w / 2, tick_rect().y + tick_rect().h / 2);
}

}  // namespace silver
