# Launcher

`re-silver-launcher` (`.exe` on Windows, source in `launcher/`) lets players choose settings in a window. Anvil supplies the window, widgets, ini handling, mod list and messages through `anvil::launcher` and `anvil::launcher_ui` (anvil `docs/launcher.md` and `docs/launcher-ui.md`). The launcher also builds on macOS and [Linux](linux.md). This repo declares the parts specific to Silver.

- `launcher/silver_launcher.cpp`: pages and controls, the two ini files, the game folder check, key names, pictures, the command line of `re-silver.exe`.
- `launcher/art/title.png` (the start page, edge to edge), `lettering.png` (the logo) and `spine.png` (the DVD spine beside the settings pages), plus `docs/images/icon.png`, all built into the exe. The pictures are composed from the artwork of the original game; the raw art is not in the repository.

On Windows setup and the portable zip put it beside `re-silver.exe`; the shortcuts of the Start menu and the desktop point to it. It needs no admin rights (Win32, `v141_xp`, static runtime). Something the launcher cannot do is added in anvil for all games, not here.

## Where it writes

The launcher and game keep their files beside the program when its folder is writable. If it is read-only, they write to `%APPDATA%\re-silver` on Windows, `~/Library/Application Support/re-silver` on macOS, or `$XDG_CONFIG_HOME/re-silver` on Linux (`~/.config/re-silver` if unset). Existing files stay in place. If there are settings in both folders, the user copy takes precedence. The shared path policy is in `engine/core/player_files.h` and anvil's `re/user_dir.h`. Tests `report_folder_names_no_write_rights` and `report_portable_files_beside_program` cover the two choices.

- **`silver.ini`** holds the engine's settings. The launcher uses the engine's `parse_settings` and `format_settings` (`engine/game/settings.*`) for old German key names, clamping and spelling. When a control changes, both the launcher and the game drop unknown keys when saving.
- **`launcher.ini`**, section `[launcher]`, holds `game`, `room`, `new_game`, `extra` and the lasting start switches. Launcher, setup and game use `re::IniFile` (anvil `re/ini.h`): an existing file keeps its encoding (release 0.15.0 wrote UTF-16), a new one is UTF-8 (SIL-7813). An ANSI file of release 0.14.0 or older is converted to UTF-8 when read (`setup::upgrade_ansi_ini`), because anvil cannot read the system code page under the UTF-8 manifest (SIL-5950). Tests `unicode_path_*`, `launcher_reads_and_writes_both_ini_files`.
- **`mods\load_order.txt`**: order and ticks of the mod list.
- Without a stored folder it looks for the GOG installation and then beside the launcher. A stored folder that fails the check is replaced by one of these, if one passes.

**`silver.log`** begins with the version, the system and the release of Silver (`setup::log_head`, `setup/log_head.cpp`), and the game writes a `Step:` line before each part of its start: the last one in a log that ends early says where it stopped. If the game exits with an error within ten seconds of Play, the launcher shows the path and offers **Open the log**. Tests `report_start_failure` and `report_start_failure_log*`.

The game stores saves in `saves/`. Explicit `-ini`, `-saves`, `-log` and `-mods` paths override the corresponding game defaults.

**One-time switches are not stored** (re-playbook section 11): they go along with the next Play and never into `launcher.ini`, also not when typed under "More switches". Capture, input, autopilot, snapshot, speed and showcase switches are of this kind: an ordinary start must not run unseen, quit by itself, play itself, overwrite files, begin at an old state or run fast and silent. Test `launcher_one_shot_switches` lists them.

**Every game started from the launcher has a window** (SIL-6035). `-background` and `-headless` are no controls and are dropped from "More switches": Play would start a game nobody sees. A launcher that itself runs unattended hands its background mode on to the game (tests). Test `launcher_never_hides_the_game`.

## Controls

The frame holds the game folder ("Silver folder", `-data`) with the result of the check the setup uses (`setup::check_game_dir`): version found, version unknown (warning) or first missing file (Play is off).

| Page | Control | Effect |
|---|---|---|
| Game | Skip the intro movies | `skip_intro` (default on) |
| Game | Original mode | `original_mode`: saving at the chronicler only, intro, classic controls, no mods; the own values stay stored |
| Game | Allow saving anywhere, Unlimited party | `save_anywhere`, `unlimited_party` |
| Game | Cheats: teleporter for testers | `cheats` (default off): tab Teleporter in the in-game menu, never in original mode |
| Game | Your name, Your figure as a guest (co-op) | `player_name`, `player_figure` |
| Game | Energy bars, next ranged weapon, pie menu closes, Dialogue | `energy_bar_always`, `auto_weapon_change`, `menu_auto_close`, `dialogue` |
| Picture | Window mode | `window` (window, borderless, fullscreen with a mode change) |
| Picture | Window size, Resolution | `window_scale`; `width` and `height` (automatic, the screen's modes from 640x480, or typed like `2560x1080`) |
| Picture | Picture, whole numbers, Borders, Brightness | `aspect`, `integer_scale`, `borders`, `brightness` |
| Picture | Sharp figures, Output, Scaling | `sharp`, `renderer`, `filter` (Direct3D 9 only) |
| Sound | Effects, Music, Speech | `sfx_volume`, `music_volume`, `speech_volume` |
| Controls | Controls, Menu key, Left hand mouse | `controls`, `menu_key` (F4, F9 to F12, Insert, Home, End, Pause), `left_handed_mouse` |
| Controls | one key per action | `key_<action>`; click and press the key, "none" frees it |
| Mods | Load order, Install a mod (.zip), Open the mods folder, Reload | `mods\load_order.txt`; version, author, "Lua", why a mod is not loaded, and below the list what the upper of two mods replaces (the engine's own `ModSet`, unsaved ticks included). Greyed in original mode |
| Workshop, Developer | switches | `-mute`, `-input`, `-shot`, `-shot-at`, `-quit`, `-shot-tick`, `-quit-tick`, `-speed`, `-scale`, `-controls`, `-sharp`, `-output`, `-res`, `-snapshot-tick`, `-load`, `-snapshot`, `-snapshot-dir`, `-saves`, `-ini` |
| Workshop, Developer | More switches, Developer tabs in the in-game menu | appended to the command line; `developer_tabs` |
| Workshop, Start state | Room, Start in the game | `-game area/room` or `-game` instead of the menus |
| Workshop, Start state | start state | `-arrive`, `-state`, `-hero`, `-enemy`, `-item`, `-equip`, `-gold`, `-drop`, `-orbs`, `-orb-level`, `-magic-modern` (lists separated by spaces) |
| Workshop, Playthrough | autopilot and watching | `-combat-bot`, `-autopilot`, `-autopilot-seed`, `-autopilot-from`, `-autopilot-to`, `-autopilot-saves`, `-showcase`, `-showcase-sound`, `-showcase-hold`, `-showcase-window`, `-showcase-speed`, `-showcase-record`, `-showcase-tempo` (`docs/durchspielen.md`). With `-showcase` only the folder, `-mute`, `-shot`, `-shot-tick`, `-quit`, `-quit-tick`, `-autopilot-*` and `-showcase-*` go along |

What the switches do: `docs/module-ablauf.md` and `app/game_shell.h`.

## A new switch or setting

- Start switch: one row in `kDevSwitches` (`launcher/silver_launcher.cpp`). Field, `launcher.ini` key and command line follow from it; `true` at the end marks a one-time switch, and the test gets its name.
- Setting of `silver.ini`: one control in `Launcher::declare`, with the key as its id and the section `format_settings` writes. A setting with a row in the in-game menu also goes into `engine/game/settings_menu.cpp`.
- `launcher_covers_engine` reads every `== "-name"` in `app/*.cpp` and every `key == "..."` in `engine/game/settings.cpp` and fails if one has neither a control nor an exception with a reason.

## Command line of the launcher

The switches are anvil's: `-play`, `-save`, `-set ID=VALUE`, `-tab PAGE`, `-ini FILE` (another `silver.ini`, passed on to the game), `-data FOLDER`, `-install ZIP`, `-dump FILE`, and for unattended runs `-background`, `-shot FILE`, `-quit [SECONDS]`, `-size WxH`. Unattended runs show no window and neither read nor write the player's settings. Never start it directly from a script: `uv run --no-project python -I tools/hidden.py --timeout 60 <exe> ...`.

Pictures for the README: `tools/shots.py` (`docs/images/shots.txt`).

## Not checked

Windows XP (the test machine is not available). The exe passes `tools/xp_check.py`.
