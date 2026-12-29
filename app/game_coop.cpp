#include "game_coop.h"

#include <algorithm>

#include "coop/guest.h"
#include "coop/host.h"
#include "coop/protocol.h"
#include "core/log.h"
#include "game/game_session.h"
#include "game/settings.h"
#include "game_view.h"
#include "net/lan.h"
#include "platform/clock.h"
#include "ui/hud.h"

namespace silver {

using ui::CoopAction;
using ui::CoopPage;
using ui::Own;

namespace {

std::vector<CoopPage::Figure> figures() {
    std::vector<CoopPage::Figure> out;
    out.reserve(coop::kFigures.size());
    for (const coop::Figure& f : coop::kFigures) out.push_back({f.name, ui::hero_portrait(f.folder)});
    return out;
}

Own reason(coop::Guest::End end) {
    switch (end) {
        case coop::Guest::End::NoAnswer:
            return Own::CoopNoAnswer;
        case coop::Guest::End::Version:
            return Own::CoopVersion;
        case coop::Guest::End::Full:
            return Own::CoopFull;
        default:
            return Own::CoopLost;
    }
}

}  // namespace

CoopShell::CoopShell(const ui::UiAssets& assets) : assets_(assets), page_(assets, figures()) {}
CoopShell::~CoopShell() = default;

void CoopShell::open_page(CoopPage::Mode mode, const game::Settings& settings) {
    page_.set_player(settings.player_name, settings.player_figure);
    page_.set_message({});
    page_.open(mode, host_ != nullptr);
    if (mode != CoopPage::Mode::MainMenu || search_) return;
    std::string error;
    search_ = net::LanSearch::open(coop::kSearchPort, error);
    if (!search_) log_line("Koop: keine Suche im Netz: %s", error.c_str());
}

bool CoopShell::host(const game::Settings& settings) {
    if (host_) return true;
    guest_.reset();
    std::string error;
    host_ = coop::Host::open(settings.player_name, coop::kGamePort, coop::kSearchPort, error);
    if (host_) return true;
    log_line("Koop: %s", error.c_str());
    page_.set_message(assets_.own(Own::CoopPort));
    return false;
}

void CoopShell::join(const std::string& address, unsigned short port, const game::Settings& settings) {
    coop::Hello hello;
    hello.name = settings.player_name;
    hello.figure = uint8_t(settings.player_figure);
    std::string error;
    guest_ = coop::Guest::join(address, port, hello, now_seconds(), error);
    if (!guest_) log_line("Koop: %s", error.c_str());
    page_.set_message(assets_.own(guest_ ? Own::CoopConnecting : Own::CoopNoAnswer));
}

void CoopShell::close(GameView* game) {
    if (game) {
        game->set_coop(nullptr, nullptr);
        if (host_) game->session().remove_guests();
    }
    if (host_) log_line("Koop: geschlossen");
    host_.reset();
    guest_.reset();
}

void CoopShell::attach(GameView& game) {
    search_.reset();
    if (host_) host_->new_session();
    game.set_coop(host_.get(), guest_.get());
}

void CoopShell::wait() {
    if (host_) host_->receive(nullptr, false, now_seconds());
    if (guest_) guest_->update(now_seconds());
}

bool CoopShell::may_enter() const {
    return guest_ && guest_->playing();
}

void CoopShell::log_state(GameView& game) {
    const game::GameSession& s = game.session();
    if ((!host_ && !guest_) || !s.has_room() || s.ticks() == logged_tick_) return;
    logged_tick_ = s.ticks();
    std::string line;
    const auto foes = s.foes();
    for (const auto& entry : s.actors()) {
        const game::Actor& a = entry.second;
        const bool foe = std::find(foes.begin(), foes.end(), &a) != foes.end();
        const bool hero = std::any_of(s.party().begin(), s.party().end(),
                                      [&](const auto& member) { return member.handle == a.handle; });
        if (!foe && !hero) continue;
        line += " " + (foe ? "foe" : a.id) + ":" + std::to_string(a.player) + "," + std::to_string(int(a.position.x)) +
                "," + std::to_string(int(a.position.z)) + "," + std::to_string(a.dead ? 0 : a.hp);
    }
    if (s.waiting_exit() >= 0) line += " waiting";
    log_line("Koop-Takt %lld %s%s", (long long)logged_tick_, s.room().name.c_str(), line.c_str());
}

bool CoopShell::lost() {
    if (!guest_ || guest_->ended() == coop::Guest::End::None) return false;
    page_.set_message(assets_.own(reason(guest_->ended())));
    guest_.reset();
    return true;
}

void CoopShell::search() {
    if (!search_) return;
    search_->update(now_seconds());
    found_ = search_->games();
    std::vector<std::string> lines;
    lines.reserve(found_.size());
    for (const net::LanGame& g : found_)
        lines.push_back(g.name + "  " + std::to_string(g.players) + "/" + std::to_string(g.max_players) +
                        (g.version == coop::kProtocolVersion ? "" : "  (!)"));
    page_.set_games(std::move(lines));
}

CoopShell::Next CoopShell::update_page(const ui::UiInput& in, const std::string& typed, game::Settings& settings,
                                       bool& changed, GameView* game) {
    if (page_.mode() == CoopPage::Mode::MainMenu) search();
    if (host_) page_.set_guests(host_->names());
    const CoopAction a = page_.update(in, typed);
    if (settings.player_name != page_.name() || settings.player_figure != page_.figure()) {
        settings.player_name = page_.name();
        settings.player_figure = page_.figure();
        changed = true;
    }
    switch (a.kind) {
        case CoopAction::Back:
            search_.reset();
            if (!game) close(nullptr);
            return Next::Back;
        case CoopAction::HostNewGame:
            return host(settings) ? Next::NewGame : Next::None;
        case CoopAction::HostSavedGame:
            return host(settings) ? Next::SavedGame : Next::None;
        case CoopAction::OpenGame:
            if (game && host(settings)) attach(*game);
            page_.open(page_.mode(), host_ != nullptr);
            break;
        case CoopAction::CloseGame:
            close(game);
            page_.open(page_.mode(), false);
            break;
        case CoopAction::JoinListed:
            if (a.index >= 0 && size_t(a.index) < found_.size())
                join(net::ip_string(found_[size_t(a.index)].ip), found_[size_t(a.index)].port, settings);
            break;
        case CoopAction::JoinAddress:
            join(page_.address(), coop::kGamePort, settings);
            break;
        case CoopAction::Changed:
        case CoopAction::None:
            break;
    }
    return Next::None;
}

}  // namespace silver
