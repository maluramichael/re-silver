#pragma once
#include <string>
#include <utility>
#include <vector>

#include "ui/ui_assets.h"
#include "ui/widgets.h"

namespace silver {
class Surface;
}

namespace silver::ui {

struct CoopAction {
    enum Kind {
        None,
        Back,
        HostNewGame,    // open a new game for guests
        HostSavedGame,  // pick a saved game and open that
        OpenGame,       // guests may come into the running game
        CloseGame,
        JoinListed,   // game `index` of the list
        JoinAddress,  // what is typed as the address
        Changed,      // name or figure, worth storing
    };
    Kind kind = None;
    int index = -1;
};

// Co-op in the game itself (docs/coop.md): from the main menu host or join, from the game menu open the running
// game and see who is there. The page knows nothing about the network, app/game_coop fills it.
class CoopPage {
public:
    enum class Mode { MainMenu, Game };
    struct Figure {
        std::string name;
        int portrait = 0;  // c_ports.spr
    };

    CoopPage(const UiAssets& assets, std::vector<Figure> figures);
    void open(Mode mode, bool hosting);
    void set_player(const std::string& name, int figure);
    void set_games(std::vector<std::string> games);  // found in the network, one line each
    void set_guests(std::vector<std::string> names) { guests_ = std::move(names); }
    void set_message(std::string text) { message_ = std::move(text); }
    Mode mode() const { return mode_; }
    const std::string& name() const { return name_; }
    const std::string& address() const { return address_; }
    int figure() const { return figure_; }
    const std::vector<Button>& buttons() const { return buttons_; }
    Rect figure_rect(int i) const;
    Rect name_rect() const;
    Rect address_rect() const;

    // typed: characters of this tick (Windows-1252), backspace comes as kKeyBack in `in`.
    CoopAction update(const UiInput& in, const std::string& typed);
    void draw(Surface& s) const;

private:
    enum class Field { None, Name, Address };
    void build();
    bool type(const UiInput& in, const std::string& typed);
    CoopAction button(int id) const;
    void draw_field(Surface& s, Field field, Own label, const Rect& r, const std::string& text) const;

    const UiAssets& assets_;
    std::vector<Figure> figures_;
    Mode mode_ = Mode::MainMenu;
    bool hosting_ = false;
    Field field_ = Field::None;
    std::string name_, address_, message_;
    int figure_ = 0;
    ListBox games_;
    std::vector<std::string> guests_;
    std::vector<Button> buttons_;
};

}  // namespace silver::ui
