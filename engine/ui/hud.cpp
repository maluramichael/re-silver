#include "ui/hud.h"

#include <algorithm>

#include "gfx/surface.h"

namespace silver::ui {

void draw_level_up(Surface& s, const UiAssets& assets, int ticks_left) {
    if (ticks_left <= 0) return;
    const Font& font = assets.font("font");
    const std::string text = assets.strings().get("LEVELUP");
    const bool marked = (349 / 16 - (ticks_left - 1) / 16) % 2 == 0;  // die Exe zählt von 350 herunter
    font.draw(s, marked ? assets.text_palette(TextColor::Red) : assets.palette(), 328 - font.text_width(text) / 2, 230,
              text);
}

int hero_portrait(const std::string& folder) {
    static const char* const kFolders[] = {"cagen", "chiaro", "david", "vivienne", "jug", "sekune"};
    for (int i = 0; i < 6; ++i)
        if (folder == kFolders[i]) return i;
    return -1;
}

uint8_t upper_1252(uint8_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 0xe0 && c <= 0xfe && c != 0xf7) ? uint8_t(c - 32) : c;
}

std::vector<std::string> item_name_lines(const std::string& name) {
    std::vector<std::string> out(1);
    for (char ch : name) {
        const uint8_t c = upper_1252(uint8_t(ch));
        if (c != ' ') out.back() += char(c);
        if ((c == ' ' || c == '-') && !out.back().empty()) out.emplace_back();
    }
    if (out.back().empty()) out.pop_back();
    return out;
}

const OrbInfo kOrbs[8] = {
    {"fireorb", 8, "F_MAGIC"},  {"iceorb", 12, "I_MAGIC"},  {"earthorb", 9, "E_MAGIC"},   {"lifeorb", 10, "LF_MAGIC"},
    {"timeorb", 15, "T_MAGIC"}, {"acidorb", 13, "A_MAGIC"}, {"lningorb", 11, "LN_MAGIC"}, {"lightorb", 14, "LT_MAGIC"},
};

namespace {
constexpr int kPortraitX = 22;  // Mitte des ersten Porträts
constexpr int kPortraitY = 22;
constexpr int kPortraitStep = 34;

double fraction(int v, int max) {
    return max > 0 ? std::clamp(double(v) / max, 0.0, 1.0) : 0.0;
}
}  // namespace

int health_bar_frame(double f) {
    if (f > 0.8) return 23;
    if (f > 0.6) return 24;
    if (f > 0.4) return 25;
    if (f > 0.2) return 26;
    return 27;
}

int magic_bar_frame(double f) {
    if (f > 0.8) return 18;
    if (f > 0.6) return 19;
    if (f > 0.4) return 20;
    if (f > 0.2) return 21;
    return 22;
}

Hud::Hud(const UiAssets& assets) : assets_(assets) {}

// c_ports.spr: 22x30, links -10, oben -14
Rect Hud::portrait_rect(int i) const {
    return {kPortraitX + i * kPortraitStep - 10, kPortraitY - 14, 22, 30};
}

HudAction Hud::update(const UiInput& in, const PartyView& party) {
    HudAction a;
    for (int i = 0; i < int(party.heroes.size()); ++i) {
        if (!portrait_rect(i).contains(in.mouse_x, in.mouse_y)) continue;
        if (in.left_pressed) a = {HudAction::SelectHero, i};
        if (in.right_pressed) a = {HudAction::AddHero, i};
    }
    return a;
}

void Hud::draw(Surface& s, const PartyView& party, double seconds) const {
    const Palette& pal = assets_.palette();
    const SpriteSet& ports = assets_.sprites("c_ports");
    const SpriteSet& panel = assets_.sprites("c_panel");
    const SpriteSet& spells = assets_.sprites("c_spells");
    const int n = int(party.heroes.size());
    if (party.dispersal && n > 1) {
        // Weiße Kette zwischen den Porträts (Handbuch S. 9); als Linie gezeichnet, ein Kettenbild ist nicht bekannt.
        s.fill_rect(kPortraitX, kPortraitY - 1, (n - 1) * kPortraitStep, 2, pal.color(15));
    }
    for (int i = 0; i < n; ++i) {
        const HeroView& h = party.heroes[size_t(i)];
        const int cx = kPortraitX + i * kPortraitStep, cy = kPortraitY;
        const Rect r = portrait_rect(i);
        if (h.primary || h.selected)
            frame_rect(s, Rect{r.x - 2, r.y - 2, r.w + 4, r.h + 4}, pal.color(h.primary ? 70 : 84), 2);
        if (h.hp <= 0 && h.portrait >= 0 && h.portrait < 7)
            assets_.sprites("c_gports").draw(s, pal, h.portrait, cx, cy);  // grau: Held am Boden (vermutet)
        else
            ports.draw(s, pal, h.portrait, cx, cy);
        if (h.effect >= 0) spells.draw(s, pal, h.effect, cx, cy);
        if (h.orb >= 0 && h.orb < 8) {
            const SpriteSet& orb = assets_.sprites(kOrbs[h.orb].sheet);
            SpriteAnimPlayer p(orb.sheet().anims.at(0), orb.size());
            p.set_time(seconds);
            orb.draw(s, pal, p.frame(), cx + 9, cy - 12);
        }
        if (!party.energy_bars) continue;
        // drei Balken untereinander, Mitte wie das Porträt
        const int by = cy + 21;
        // NOLINTBEGIN(bugprone-incorrect-roundings): Anteile 0 bis 1, nie negativ, + 0,5 rundet richtig.
        const double fh = fraction(h.hp, h.hp_max), fm = fraction(h.mp, h.mp_max);
        panel.draw(s, pal, 17, cx, by);
        panel.draw_clipped(s, pal, health_bar_frame(fh), cx, by, int(20 * fh + 0.5));
        panel.draw(s, pal, 17, cx, by + 5);
        panel.draw_clipped(s, pal, magic_bar_frame(fm), cx, by + 5, int(20 * fm + 0.5));
        if (h.shield_max > 0) {
            const double fs = fraction(h.shield, h.shield_max);
            panel.draw(s, pal, 17, cx, by + 10);
            panel.draw_clipped(s, pal, kShieldBarFrame, cx, by + 10, int(20 * fs + 0.5));
        }
        // NOLINTEND(bugprone-incorrect-roundings)
    }
    // oben rechts: aufgehobener oder erhaltener Gegenstand, daneben das Spezialsymbol (p_main 7 "SP", vermutet).
    // Aufbau an der Exe (0x504c20, 0x504cf0): Ring c_items 4 und Bild um (608, 32), darunter ab 26 Pixel tiefer der
    // Name, ein Wort je Zeile (auch nach Bindestrich) im Abstand 7, höchstens bis x 637. Dass das gewöhnliche
    // Aufheben dieselbe Anzeige nutzt, ist angenommen; die Schrift (smalfont, nur Großbuchstaben) ist eigene Wahl.
    if (party.picked_up.valid()) {
        const int x = s.width() - 32;
        assets_.sprites("c_items").draw(s, pal, 4, x, 32);
        assets_.sprites(party.picked_up.sheet).draw(s, pal, party.picked_up.frame, x, 32);
        const Font& font = assets_.font("smalfont");
        int y = 58;
        for (const std::string& word : item_name_lines(party.picked_up_name)) {
            const int w = font.text_width(word);
            font.draw(s, pal, std::min(x - w / 2, s.width() - 3 - w), y, word);
            y += 7;
        }
    }
    if (party.special_ready) assets_.sprites("p_main").draw(s, pal, 7, s.width() - 76, 28);
}

}  // namespace silver::ui
