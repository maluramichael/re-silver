#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "ui/coop_page.h"

namespace silver {
class GameView;
namespace coop {
class Guest;
class Host;
}  // namespace coop
namespace net {
class LanSearch;
struct LanGame;
}  // namespace net
namespace game {
struct Settings;
}
}  // namespace silver

namespace silver {

// Co-op of the shell (docs/coop.md): owns the connection, fills the co-op page and links the connection to the
// running GameView.
class CoopShell {
public:
    // What the flow has to do after a click on the page.
    enum class Next { None, Back, NewGame, SavedGame };

    explicit CoopShell(const ui::UiAssets& assets);
    ~CoopShell();
    CoopShell(const CoopShell&) = delete;
    CoopShell& operator=(const CoopShell&) = delete;
    CoopShell(CoopShell&&) = delete;
    CoopShell& operator=(CoopShell&&) = delete;

    // ClosedGame becomes OpenGame when there is a host already.
    void open_page(ui::CoopPage::Mode mode, const game::Settings& settings);
    // game: the running one on the page of the game menu, otherwise nullptr. Name and figure go into settings.
    Next update_page(const ui::UiInput& in, const std::string& typed, game::Settings& settings, GameView* game);
    void draw_page(Surface& s) const { page_.draw(s); }

    bool host(const game::Settings& settings);
    void join(const std::string& address, unsigned short port, const game::Settings& settings);
    void close(GameView* game);
    // For every new GameView: the connection goes on with this game.
    void attach(GameView& game);
    // Once per step while no game runs: guests wait, a guest waits for his first picture.
    void wait();
    // The host has let us in and there is something to show.
    bool may_enter() const;
    bool is_guest() const { return guest_ != nullptr; }
    // Both sides of a run with -input: what this side shows, once per tick (tools/coop_smoke.py compares them).
    void log_state(GameView& game);
    // A guest whose host is gone: closes the connection and shows why on the page. Once.
    bool lost();

private:
    void search();

    const ui::UiAssets& assets_;
    ui::CoopPage page_;
    std::unique_ptr<coop::Host> host_;
    std::unique_ptr<coop::Guest> guest_;
    std::unique_ptr<net::LanSearch> search_;
    std::vector<net::LanGame> found_;
    int64_t logged_tick_ = -1;
};

}  // namespace silver
