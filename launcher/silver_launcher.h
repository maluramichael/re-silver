// What re-silver-launcher adds to the launcher of anvil (re::launcher, design "Big Box"): the controls of this game,
// its two ini files, its game folder, its key names and its box. Window and widgets are anvil's (docs/launcher.md).
// One control per setting of silver.ini and per start switch of re-silver.exe (tests/test_launcher.cpp holds this).
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "re/launcher/box_view.h"

namespace silver::launcher {

re::launcher::Info info();
// Colours, icon and our own picture; with a game folder the box shows the game's menu screen instead.
re::launcher::ui::Theme theme();

// A line "area/room": letters, digits and '_' with exactly one slash, so that no switch can hide in it.
bool valid_room(const std::string& room);

// The box, storing keys under the names of silver.ini.
class View : public re::launcher::ui::BoxView {
public:
    using BoxView::BoxView;

protected:
    std::string key_name(const re::launcher::ui::KeyInput& input) const override;
};

class Launcher : public re::launcher::Launcher {
public:
    using re::launcher::Launcher::Launcher;

    re::launcher::Picture title_picture() override;
    bool save() override;
    // The command line of re-silver.exe. Never -background or -headless: a game from the launcher has a window.
    std::vector<std::string> arguments() override;

protected:
    void declare() override;
    void loaded() override;
    std::vector<std::string> folder_candidates() override;
    re::launcher::FolderState check_folder(const std::string& folder) override;
    std::optional<std::string> read_value(const re::launcher::Control& control, const re::launcher::IniFile& ini,
                                          const re::launcher::IniRef& ref) override;
    bool write_value(const re::launcher::Control& control, re::launcher::IniFile& ini,
                     const std::string& ini_id) override;
    std::vector<re::launcher::ModConflict> mod_conflicts() override;
    void pressed(const std::string& id, re::launcher::Progress& progress) override;

private:
    void declare_mods();
    void declare_workshop();
};

}  // namespace silver::launcher
