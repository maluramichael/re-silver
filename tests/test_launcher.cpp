// What re-silver declares to the launcher of anvil (launcher/silver_launcher.cpp, docs/launcher.md), without a window:
// the command line from the controls, the two ini files of a player, and the comparison with the sources: every start
// switch of the engine and every key of silver.ini has a control or an exception with a reason.
#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "core/player_files.h"
#include "platform/start_mode.h"
#include "re/launcher/standard.h"
#include "re/launcher/system.h"
#include "silver_launcher.h"

namespace launcher = silver::launcher;
namespace ui = re::launcher::ui;
using re::launcher::Control;
using re::launcher::Kind;
using silver::test::check;

namespace {

using Words = std::vector<std::string>;

std::string source(const std::string& rel) {
    const std::vector<uint8_t> bytes = silver::read_file(std::string(SILVER_SOURCE_DIR) + "/" + rel);
    return std::string(bytes.begin(), bytes.end());
}

// Strings behind `prefix` up to the next quotation mark, if they are made of a-z, 0-9, '_' and '-'.
Words quoted_after(const std::string& text, const std::string& prefix) {
    Words out;
    for (size_t at = text.find(prefix); at != std::string::npos; at = text.find(prefix, at + 1)) {
        const size_t from = at + prefix.size();
        const size_t end = text.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-", from);
        if (end != std::string::npos && end > from && text[end] == '"') out.push_back(text.substr(from, end - from));
    }
    return out;
}

Words parser_switches(const std::string& text) {
    Words out;
    for (const std::string& s : quoted_after(text, "== \"-")) out.push_back("-" + s);
    return out;
}

// No control: the launcher sets it itself, has it under another name, or it starts a viewer and no game.
const std::set<std::string> without_control = {
    // A game without a window that only the task manager ends (SIL-6035): command line of the engine only.
    "-background", "-headless",
    // The start of the command line (-shell, -game [room]); the intro switches follow silver.ini (skip_intro).
    "-shell", "-game", "-skipintro", "-playintro", "-no-intro",
    // Developer and test-run overrides use -set -NAME[=VALUE] for one start.
    "-mute", "-input", "-shot", "-shot-at", "-quit", "-shot-tick", "-quit-tick", "-speed", "-scale", "-controls",
    "-sharp", "-output", "-res", "-snapshot-tick", "-load", "-snapshot", "-snapshot-dir", "-saves", "-ini", "-arrive",
    "-state", "-hero", "-enemy", "-item", "-equip", "-gold", "-drop", "-orbs", "-orb-level", "-magic-modern",
    "-showcase", "-showcase-sound", "-showcase-hold", "-showcase-window", "-showcase-speed", "-showcase-record",
    "-showcase-tempo", "-showcase-nomusic", "-combat-bot", "-autopilot", "-autopilot-seed", "-autopilot-from",
    "-autopilot-to", "-autopilot-saves",
    // Co-op is opened and joined on its page in the game (docs/coop.md).
    "-coop-host", "-coop-join",
    // Independent launchers query the engine and supply their own storage paths (docs/building.md).
    "-version", "-check", "-mods", "-log",
    // Viewers for single files (app/main.cpp, ui_views, gamedata_view).
    "-room", "-raw", "-sprite", "-model", "-anim", "-model-yaw", "-overlay", "-sound", "-music", "-video", "-video-dir",
    "-video-start", "-loop", "-no-room", "-actor", "-nav", "-nav-path", "-nav-exit", "-scroll", "-script-trace",
    "-menu", "-ui-demo", "-map", "-dialog", "-font", "-menu-page", "-ui-page", "-ui-steps", "-mouse", "-gamedata",
    "-gamedata-anim-s", "-gamedata-sheet", "-gamedata-page"};
// intro, aufloesung: old keys without effect. fullscreen, fullscreen_exclusive: the control "window" (window=...).
const std::set<std::string> keys_without_control = {
    "intro",          "aufloesung", "fullscreen", "fullscreen_exclusive",
    "developer_tabs",  // Developer-only in-game tabs, enabled from silver.ini.
};

struct Temp {
    std::string dir;
    Temp(const Temp&) = delete;
    Temp(Temp&&) = delete;
    Temp& operator=(const Temp&) = delete;
    Temp& operator=(Temp&&) = delete;
    // Beside the test program, so that runs of different builds do not meet.
    explicit Temp(const char* name) : dir(silver::join_path(silver::executable_dir(), std::string("test_") + name)) {
        re::launcher::make_dirs(dir);
    }
    std::string path(const std::string& name) const { return re::launcher::join_path(dir, name); }
    std::string read(const std::string& name) const {
        std::string out;
        re::launcher::read_file(path(name), &out);
        return out;
    }
    void write(const std::string& name, const std::string& text) const {
        check(re::launcher::write_file(path(name), text), "written: " + name);
    }
    ~Temp() {
        for (const char* file : {"silver.ini", "launcher.ini", "test.ini", "command.txt", "mods/load_order.txt",
                                 "mods/a/silver/x", "mods/b/silver/x", "mods/b/readme.txt", "mods/a/readme.txt"})
            silver::remove_file(path(file));
        for (const char* folder : {"mods/a/silver", "mods/b/silver", "mods/a", "mods/b", "mods"})
            silver::remove_dir(path(folder));
        silver::remove_dir(dir);
    }
};

// A started launcher and its box, never shown. Unattended unless `args` is replaced: then it reads and writes the ini
// files of its folder like a player's copy (silver_test itself runs with SILVER_BACKGROUND=1).
struct Started {
    ui::BoxView view{launcher::theme()};
    launcher::Launcher box{launcher::info(), view};
    std::string before = re::launcher::env_value("SILVER_BACKGROUND");
    explicit Started(const std::string& dir, const Words& args = {"-background", "-data", "C:\\g"}) {
        re::launcher::set_env("SILVER_BACKGROUND", "");
        view.attach(box);
        box.start(dir, args);
    }
    Started(const Started&) = delete;
    Started(Started&&) = delete;
    Started& operator=(const Started&) = delete;
    Started& operator=(Started&&) = delete;
    ~Started() { re::launcher::set_env("SILVER_BACKGROUND", before); }
    void set(const std::string& id, const std::string& value) { check(box.set(id, value), "control " + id); }
    std::string line() {
        std::string out;
        for (const std::string& word : box.arguments()) out += (out.empty() ? "" : " ") + word;
        return out;
    }
};

bool is_switch_control(const Control& c) {
    return c.has_arg && c.id != "game_dir";
}

// Every start switch the parsers of app/*.cpp know.
std::set<std::string> engine_switches() {
    std::set<std::string> found;
    for (const silver::DirEntry& entry : silver::list_directory(std::string(SILVER_SOURCE_DIR) + "/app")) {
        const std::string& file = entry.name;
        if (file.size() < 4 || file.compare(file.size() - 4, 4, ".cpp") != 0) continue;
        for (const std::string& name : parser_switches(source("app/" + file))) found.insert(name);
    }
    return found;
}

// The keys of silver.ini among `keys` that no control stores and no exception names.
std::string uncovered_keys(const re::launcher::Model& model, const Words& keys) {
    std::string out;
    for (const std::string& key : keys) {
        bool has = keys_without_control.count(key) > 0;
        for (const Control& c : model.controls())
            for (const re::launcher::IniRef& ref : c.ini) has = has || (ref.ini == "silver" && ref.key == key);
        if (!has) out += " " + key;
    }
    return out;
}

}  // namespace

SILVER_TEST(report_start_failure) {
    const Temp t("report_start_failure");
    const Started launch(t.dir);
    check(launch.box.info.id == silver::kPlayerAppId, "launcher and engine use the same user folder");
    check(launch.box.info.log_file == silver::player_files(t.dir).log(), "launcher offers the engine's log");
}

SILVER_TEST(launcher_command_line) {
    const Temp t("launcher-line");
    const auto command = [&](Words args) {
        args.insert(args.end(), {"-background", "-data", "C:\\g", "-dump", t.path("command.txt")});
        Started s(t.dir, args);
        check(s.box.run_switches() == 0, "dump engine command line");
        return t.read("command.txt");
    };
    check(command({}) == "-shell -data C:\\g\n", "default starts the game as usual");
    check(command({"-set", "-game=gno/boilarea", "-set", "-mute", "-set", "-hero=hbeth", "-set", "-hero=hjug", "-set",
                   "-shot=one picture.bmp"}) ==
              "-shell -data C:\\g -game gno/boilarea -mute -hero hbeth -hero hjug -shot \"one picture.bmp\"\n",
          "developer arguments retain order, repeated switches and spaces");
    check(command({"-set", "-showcase", "-set", "-autopilot-seed=3"}) == "-data C:\\g -showcase -autopilot-seed 3\n",
          "showcase receives its own arguments");
}

SILVER_TEST(launcher_covers_engine) {
    const std::set<std::string> found = engine_switches();
    check(found.size() > 40 && found.count("-game") && found.count("-item") && found.count("-gamedata-page"),
          "switches read from app/*.cpp (" + std::to_string(found.size()) + ")");
    const Temp t("launcher-covers");
    Started s(t.dir);
    const auto& model = s.box.model;
    std::string page_problems;
    for (const auto& problem : re::launcher::standard_problems(model)) page_problems += "\n" + problem;
    re::test::check(re::launcher::standard_problems(model).empty(), "standard launcher pages" + page_problems);
    check(model.find("cheats") && model.find("cheats")->kind == Kind::Check, "Cheats is a checkbox");
    Words want;
    for (const std::string& name : found)
        if (!without_control.count(name)) want.push_back(name);
    std::string missing;
    for (const std::string& name : s.box.model.uncovered_switches(want)) missing += " " + name;
    check(missing.empty(), "every switch has a control or an exception with a reason:" + missing);
    std::string stale;
    for (const Control& c : s.box.model.controls()) {
        if (!is_switch_control(c)) continue;
        const std::string name = c.arg.on.empty() ? c.arg.name : c.arg.on[0];
        if (!found.count(name)) stale += " " + name;
    }
    check(stale.empty(), "no control for a switch the engine does not know:" + stale);

    const auto uncovered = [&](const Words& keys) { return uncovered_keys(s.box.model, keys); };
    const Words keys = quoted_after(source("engine/game/settings.cpp"), "key == \"");
    check(keys.size() >= 20 && uncovered(keys).empty(),
          "every one of the " + std::to_string(keys.size()) + " keys of silver.ini has a control:" + uncovered(keys));

    // Counter-probe: a new switch and a new key without a control are noticed.
    const Words fresh = parser_switches("else if (a == \"-new-switch\") o.x = next();");
    check(fresh == Words{"-new-switch"} && s.box.model.uncovered_switches(fresh) == fresh, "counter-probe: switch");
    check(uncovered(quoted_after("else if (key == \"new_value\") set_int(s.x, 0, 1);", "key == \"")) == " new_value",
          "counter-probe: key");
}

// No control starts a game without a window (SIL-6035): the launcher closes after Play, and only the task manager
// could end it. anvil sets SILVER_BACKGROUND for unattended runs of the launcher only.
SILVER_TEST(launcher_never_hides_the_game) {
    const auto hidden = [](const Words& args) { return silver::hides_window(args, "0"); };
    const Temp t("launcher-hide");
    Started s(t.dir);
    for (const Control& c : s.box.model.controls()) {
        if (!is_switch_control(c)) continue;
        s.set(c.id, c.kind == Kind::Check ? "1" : "7");
        check(!hidden(s.box.arguments()), "no control hides the game: " + c.id);
    }
    check(!hidden(s.box.arguments()), "all of them together neither");
    check(hidden({"-shell", "-background"}) && hidden({"-shell", "-headless"}), "counter-probe: both are noticed");
}

// One-time switches (re-playbook section 11): for this start, never in launcher.ini.
SILVER_TEST(launcher_one_shot_switches) {
    const Temp t("launcher-once");
    t.write("launcher.ini",
            "[launcher]\r\nshot=old.bmp\r\nquit=4\r\nmute=1\r\n"
            "room=gno/boilarea\r\nnew_game=1\r\nextra=-quit-tick 9 -scale 3 -headless\r\n");
    Started s(t.dir, {"-set", "-shot=one picture.bmp", "-set", "-autopilot"});
    check(s.box.save(), "saved");
    check(t.read("launcher.ini").find("one picture.bmp") == std::string::npos, "developer arguments are not stored");
    Started again(t.dir, {"-data", "C:\\g"});
    check(again.line() == "-shell -data C:\\g", "legacy developer values do not affect Play");
}

// The files of a player keep working: silver.ini with old German key names goes through the engine's parser, and
// launcher.ini stays what the game reads with the profile functions of Windows, also with umlauts.
SILVER_TEST(launcher_reads_and_writes_both_ini_files) {
    const Temp t("launcher-ini");
    t.write("silver.ini", "helligkeit=70\r\n[display]\r\nwindow=borderless\r\nkey_map=none\r\n");
    Started s(t.dir, {});
    const auto& m = s.box.model;
    check(m.value("brightness") == "70" && m.value("window") == "borderless" && m.value("key_map") == "none" &&
              m.value("menu_key") == "F10" && m.checked("skip_intro") && m.value("resolution") == "0x0",
          "old keys, set keys and defaults");
    s.set("key_hero1", "K");
    s.set("resolution", "2560x1080");
    s.set("original_mode", "1");
    const std::string folder = "C:\\Spiele\\Silb\xC3\xA4r";  // "Silbär"
    s.set("game_dir", folder);
    check(s.box.save(), "saved");
    const std::string ini = t.read("silver.ini");
    for (const char* line : {"brightness=70", "window=borderless", "key_map=none", "key_hero1=K", "width=2560",
                             "height=1080", "original_mode=yes"})
        check(ini.find(line) != std::string::npos, std::string("silver.ini: ") + line);
    re::launcher::IniFile own_ini;
    own_ini.parse(t.read("launcher.ini"));
    check(own_ini.get("launcher", "game") == folder, "launcher.ini keeps the folder as UTF-8");
    const Started again(t.dir, {});
    check(again.box.model.value("key_hero1") == "K" && again.box.model.value("resolution") == "2560x1080",
          "and the launcher reads it all back");
}

// The list of conflicts is what the engine replaces (mods::ModSet), not every file two mods share.
SILVER_TEST(launcher_mod_conflicts_are_the_engines) {
    const Temp t("launcher-mods");
    for (const char* file : {"mods/a/silver/x", "mods/b/silver/x", "mods/a/readme.txt", "mods/b/readme.txt"})
        t.write(file, "1");
    t.write("mods/load_order.txt", "b\r\na\r\n");
    Started s(t.dir);
    const std::vector<re::launcher::ModConflict> found = s.box.conflicts();
    check(found.size() == 1 && found[0].what == "silver/x" && found[0].winner == "b" && found[0].loser == "a",
          "one conflict, the upper one wins");
}

// Every page of the box draws with our theme, readable, down to the smallest window.
SILVER_TEST(launcher_box_draws_every_page) {
    for (const std::string& problem : ui::theme_problems(launcher::theme())) check(false, problem);
    const Temp t("launcher-draw");
    Started s(t.dir);
    for (const int width : {1180, 640})
        for (const re::launcher::Page& page : s.box.model.visible_pages()) {
            s.view.resize(width, width == 640 ? 480 : 740, 1.0f);
            s.view.show(page.id, "");
            check(s.view.render().picture().width == width, "drawn: " + page.id);
        }
}
