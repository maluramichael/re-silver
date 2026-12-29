#include "coop_link.h"

#include <exception>
#include <string>

#include "coop/guest.h"
#include "coop/host.h"
#include "core/log.h"
#include "game/game_session.h"
#include "game/mirror.h"
#include "gfx/surface.h"
#include "platform/clock.h"
#include "ui/ui_assets.h"
#include "ui/widgets.h"

namespace silver {

void CoopLink::connect(coop::Host* host, coop::Guest* guest) {
    host_ = host;
    guest_ = guest;
}

bool CoopLink::has_guests() const {
    return host_ && host_->guests() > 0;
}

void CoopLink::order(game::GameSession& s) const {
    for (const game::Command& c : s.take_commands()) guest_->order(c);
}

void CoopLink::serve(game::GameSession& s, bool running) {
    if (!host_) return;
    host_->receive(&s, running, now_seconds());
    host_->send(s, sounds_.take(), running, now_seconds());
}

CoopLink::Shown CoopLink::show_host(game::GameSession& s) {
    guest_->update(now_seconds());
    const auto picture = guest_->take_state();
    if (picture) {
        try {
            game::show_mirror(s, {picture->state.data(), picture->state.size()}, guest_->player());
        } catch (const std::exception& e) {
            log_line("Koop: %s", e.what());
            guest_->end(coop::Guest::End::Broken);
            return Shown::Nothing;
        }
        if (picture->new_game) {
            sounds_.stop_room_sounds();
            game::start_mirror_loops(s);
        }
    }
    for (const coop::SoundEvent& e : guest_->take_sounds()) coop::play_event(sounds_, e);
    if (!picture) return Shown::Nothing;
    return picture->new_game ? Shown::NewGame : Shown::SameGame;
}

void CoopLink::draw(Surface& s, const ui::UiAssets& assets, const game::GameSession& session) const {
    constexpr int kTop = 60;
    const bool paused = guest_ && !guest_->host_running();
    if (!paused && session.waiting_exit() < 0) return;
    const std::string text = assets.own(paused ? ui::Own::CoopPaused : ui::Own::CoopWaiting);
    const ui::Font& font = assets.font("systfont");
    const int width = font.text_width(text), x = (s.width() - width) / 2;
    ui::shade_rect(s, ui::Rect{x - 8, kTop - 4, width + 16, font.line_height() + 8}, 0, 150);
    font.draw(s, assets.text_palette(ui::TextColor::Brown), x, kTop, text);
}

}  // namespace silver
