// The Silver-specific settings of the shared installer (docs/installer.md).
#include <windows.h>

#include <filesystem>

#include "anvil_setup.h"
#include "game_check.h"
#include "re/file.h"

namespace {

namespace setup = re::setup;
namespace silver_setup = silver::setup;

setup::GameCheck status_text(const std::string& game) {
    const silver_setup::GameCheck check = silver_setup::check_game_dir(std::filesystem::u8path(game).wstring());
    switch (check.state) {
        case silver_setup::GameState::Missing:
            return {setup::GameState::Missing,
                    "No Silver installation in this folder (" + std::filesystem::path(check.missing).u8string() +
                        " is missing). Choose the folder that contains silver.exe and the silver subfolder."};
        case silver_setup::GameState::Known:
            return {setup::GameState::Known,
                    "Found Silver (" + std::filesystem::path(check.version).u8string() + "). Ready to install."};
        case silver_setup::GameState::Unknown:
            return {
                setup::GameState::Unknown,
                "Silver found, but this version is unknown. If you try it, please report these values:\nsilver.exe " +
                    (check.exe_sha256.empty() ? "missing or not readable" : check.exe_sha256) + "\nglobal.eng " +
                    check.text_sha256};
    }
    return {};
}

bool remember_game(const setup::Places& places, const setup::Choice& choice, const setup::Progress&,
                   std::string* error) {
    const std::string ini = re::join_path(places.install_dir, "launcher.ini");
    if (re::file_exists(ini) || re::dir_exists(ini)) return true;
    if (silver_setup::write_launcher_game(std::filesystem::u8path(places.install_dir).wstring(),
                                          std::filesystem::u8path(choice.game).wstring()))
        return true;
    *error = "Could not write the Silver folder to " + ini + ".";
    return false;
}

}  // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
    setup::Spec spec = setup::packed_spec();
    spec.display_name = spec.name;
    spec.publisher = spec.name;
    spec.background_env = "SILVER_BACKGROUND";
    spec.icon_file = spec.engine;
    spec.menu_folder = spec.name;
    spec.game_value = "SilverDir";
    spec.links = {{spec.name, spec.launcher, "", false}, {spec.name, spec.launcher, "", true}};
    spec.remove = {"silver.log"};
    spec.texts = {
        "re-silver is a new engine for Silver (Spiral House, 1999). It needs your own installed copy of Silver.",
        "Silver folder (the one with silver.exe and the silver subfolder):", "Choose the Silver folder.",
        "Your settings, saved games and mods are kept."};
    spec.check = status_text;
    spec.likely_folders = [] {
        return std::vector<std::string>{std::filesystem::path(silver_setup::find_gog_dir()).u8string()};
    };
    spec.after_install = remember_game;
    return setup::run(instance, spec);
}
