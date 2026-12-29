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
#include "platform/start_mode.h"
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
    // Co-op is opened and joined on its page in the game (docs/coop.md).
    "-coop-host", "-coop-join",
    // Viewers for single files (app/main.cpp, ui_views, gamedata_view).
    "-room", "-raw", "-sprite", "-model", "-anim", "-model-yaw", "-overlay", "-sound", "-music", "-video", "-video-dir",
    "-video-start", "-loop", "-no-room", "-actor", "-nav", "-nav-path", "-nav-exit", "-scroll", "-script-trace",
    "-menu", "-ui-demo", "-map", "-dialog", "-font", "-menu-page", "-ui-page", "-ui-steps", "-mouse", "-gamedata",
    "-gamedata-anim-s", "-gamedata-sheet", "-gamedata-page"};
// intro, aufloesung: old keys without effect. fullscreen, fullscreen_exclusive: the control "window" (window=...).
const std::set<std::string> keys_without_control = {"intro", "aufloesung", "fullscreen", "fullscreen_exclusive"};

struct Temp {
    std::string dir;
    Temp(const Temp&) = delete;
    Temp(Temp&&) = delete;
    Temp& operator=(const Temp&) = delete;
    Temp& operator=(Temp&&) = delete;
    // Beside the test program, so that runs of different builds do not meet.
    explicit Temp(const char* name) : dir(silver::path_join(silver::exe_directory(), std::string("test_") + name)) {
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
        for (const char* file : {"silver.ini", "launcher.ini", "test.ini", "mods/load_order.txt", "mods/a/silver/x",
                                 "mods/b/silver/x", "mods/b/readme.txt", "mods/a/readme.txt"})
            silver::remove_file(path(file));
        for (const char* folder : {"mods/a/silver", "mods/b/silver", "mods/a", "mods/b", "mods"})
            silver::remove_directory(path(folder));
        silver::remove_directory(dir);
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

SILVER_TEST(launcher_command_line) {
    const Temp t("launcher-line");
    Started s(t.dir);
    check(s.line() == "-shell -data C:\\g", "nothing chosen: the game as usual: " + s.line());
    s.set("mute", "1");
    s.set("room", "gno/boilarea");
    s.set("shot", "C:\\my pictures\\a.bmp");
    s.set("shot_at", "2.5");
    s.set("quit", "4");
    s.set("hero", " hbeth  hjug ");
    s.set("extra", "-scale 2");
    check(s.line() ==
              "-game gno/boilarea -data C:\\g -mute -shot C:\\my pictures\\a.bmp -shot-at 2.5 -quit 4 "
              "-hero hbeth -hero hjug -scale 2",
          "start room, capture, time limit, one switch per item, more switches last: " + s.line());
    s.set("showcase", "1");
    s.set("showcase_speed", "4");
    s.set("autopilot_seed", "3");
    s.set("autopilot_from", "06_keller");
    check(s.line() ==
              "-data C:\\g -mute -shot C:\\my pictures\\a.bmp -quit 4 -showcase -showcase-speed 4 "
              "-autopilot-seed 3 -autopilot-from 06_keller",
          "watching takes the folder, -mute, picture, end, seed and its own switches only: " + s.line());
    s.set("showcase", "0");
    s.set("room", "gno/x -mute");
    check(s.line().rfind("-shell ", 0) == 0, "an invalid room is not passed");
    check(!s.box.problems().empty(), "and blocks Play");
    s.set("room", "");
    s.set("new_game", "1");
    check(s.line().rfind("-game -data ", 0) == 0, "into the game without a room");
    using launcher::valid_room;
    check(valid_room("gno/boilarea") && valid_room("rain/cld_rd_3") && !valid_room("gno") && !valid_room("a/b/c") &&
              !valid_room("gno/boil area") && !valid_room("gno/x -quit") && !valid_room("/x") && !valid_room(""),
          "room name: area/room, nothing can be smuggled in");
}

SILVER_TEST(launcher_covers_engine) {
    const std::set<std::string> found = engine_switches();
    check(found.size() > 40 && found.count("-game") && found.count("-item") && found.count("-gamedata-page"),
          "switches read from app/*.cpp (" + std::to_string(found.size()) + ")");
    const Temp t("launcher-covers");
    Started s(t.dir);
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
    s.set("showcase", "0");  // it would drop "More switches"
    s.set("extra", "-headless -scale 2 -background");
    check(!hidden(s.box.arguments()) && s.line().find("-scale 2") != std::string::npos, "the rest goes along");
    check(hidden({"-shell", "-background"}) && hidden({"-shell", "-headless"}), "counter-probe: both are noticed");
}

// One-time switches (re-playbook section 11): for this start, never in launcher.ini.
SILVER_TEST(launcher_one_shot_switches) {
    const std::set<std::string> expected = {
        "-combat-bot",      "-autopilot",       "-autopilot-seed", "-autopilot-from", "-autopilot-to",
        "-autopilot-saves", "-input",           "-shot",           "-shot-at",        "-quit",
        "-shot-tick",       "-quit-tick",       "-speed",          "-load",           "-snapshot",
        "-snapshot-tick",   "-snapshot-dir",    "-showcase",       "-showcase-sound", "-showcase-window",
        "-showcase-speed",  "-showcase-record", "-showcase-tempo", "-showcase-hold",  "-showcase-nomusic"};
    const Temp t("launcher-once");
    // A launcher.ini of a version that still kept everything.
    t.write("launcher.ini",
            "[launcher]\r\nshot=old.bmp\r\nquit=4\r\nbackground=1\r\nmute=1\r\n"
            "extra=-quit-tick 9 -scale 3 -headless\r\n");
    Started s(t.dir, {});
    std::set<std::string> once;
    for (const Control& c : s.box.model.controls())
        if (is_switch_control(c) && c.ini.empty()) once.insert(c.arg.on.empty() ? c.arg.name : c.arg.on[0]);
    check(once == expected, "exactly these " + std::to_string(expected.size()) + " switches are for one start");
    check(s.box.model.value("shot").empty() && s.box.model.value("quit").empty() && s.box.model.checked("mute") &&
              s.box.model.value("extra") == "-scale 3",
          "old leftovers are not read, the rest is: " + s.box.model.value("extra"));
    for (const Control& c : s.box.model.controls())
        if (is_switch_control(c)) s.set(c.id, c.kind == Kind::Check ? "1" : "7");
    s.set("extra", "-shot \"one picture.bmp\" -controls modern -autopilot");
    check(s.box.save(), "saved");
    Started again(t.dir, {});
    for (const Control& c : again.box.model.controls()) {
        if (!is_switch_control(c)) continue;
        const std::string want = c.ini.empty() ? c.initial : c.kind == Kind::Check ? "1" : "7";
        check(c.value == want, "stored unless for one start: " + c.id + "=" + c.value);
    }
    check(again.box.model.value("extra") == "-controls modern", "the other switches of the line stay");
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
#ifdef _WIN32
    // UTF-8 (app/utf8.manifest), the profile function answers in UTF-16.
    wchar_t stored[MAX_PATH] = {};
    const std::string own = t.path("launcher.ini");
    std::wstring wide_own(size_t(MultiByteToWideChar(CP_UTF8, 0, own.c_str(), -1, nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, own.c_str(), -1, &wide_own[0], int(wide_own.size()));
    GetPrivateProfileStringW(L"launcher", L"game", L"?", stored, MAX_PATH, wide_own.c_str());
    check(std::wstring(stored) == L"C:\\Spiele\\Silb\u00E4r", "the game reads the folder from launcher.ini");
#else
    re::launcher::IniFile own_ini;
    own_ini.parse(t.read("launcher.ini"));
    check(own_ini.get("launcher", "game") == folder, "launcher.ini keeps the folder as UTF-8");
#endif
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
