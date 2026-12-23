# Launcher

Stand 09.12.2026. `re-silver-launcher.exe` (Quelle `launcher/`) ist das Fenster, in dem man Haken setzt, statt Schalter auf der Kommandozeile zu tippen (re-playbook Abschnitt 11). Das Setup legt ihn neben `re-silver.exe` ab, die Verknüpfungen im Startmenü und auf dem Desktop zeigen auf ihn. Er läuft ohne Adminrechte, Win32 mit Common Controls 6, v141_xp, statische Runtime.

## Wohin er schreibt

- Spieleinstellungen: `silver.ini` neben der Exe, mit demselben Code wie die Engine (`engine/game/settings.*`, `load_settings`, `save_settings`). Unbekannte Schlüssel bleiben dabei nicht erhalten (die Engine schreibt die Datei neu), bekannte werden nie verändert, ohne dass man "Save" oder "Play" drückt.
- Spielordner und Startschalter: `launcher.ini` neben der Exe, Abschnitt `[launcher]`: `game`, `room`, `new_game`, `extra` und je Dauerschalter der Schlüssel aus `kDevSwitches` (`read_ini`, `write_ini`). Fehlt der Spielordner, sucht er die GOG-Installation in der Registry.
- **Pfade mit Umlauten, Kyrillisch, CJK** (SIL-5950): `re-silver.exe`, der Launcher und `silver_test.exe` laufen mit der Codepage UTF-8 (`app/utf8.manifest`, `launcher/launcher.manifest`), die ANSI-Funktionen der Engine nehmen damit jeden Pfad. Windows wertet das ab 10 Version 1903 aus; ältere Fassungen (auch XP) bleiben bei ihrer ANSI-Codepage, Zeichen außerhalb davon gehen dort nicht. `launcher.ini` steht als UTF-16 mit BOM auf der Platte (`setup::make_unicode_ini`, auch im Setup), eine ältere ANSI-Datei wird beim Lesen übernommen. Tests `unicode_path_*`; am 23.12.2026 versteckt aus Ordnern `Müller`, `Жук Юрий` und `游戏` geprüft (beide ini-Dateien, Start, Bild). Scheitert das Schreiben, meldet der Launcher die Datei.
- **Einmal-Schalter merkt er sich nicht** (re-playbook Abschnitt 11). Sie gehen beim nächsten "Play" mit und stehen nie in `launcher.ini`, auch nicht, wenn sie unter "More switches" getippt sind; Reste aus älteren Fassungen werden beim Lesen übergangen und beim Speichern gelöscht (Test `launcher_one_shot_switches`, der genau diese Liste prüft):
  `-shot`, `-shot-at`, `-shot-tick`, `-quit`, `-quit-tick` (Aufnahme und Ende), `-input`, `-combat-bot`, `-autopilot` (Eingaben), `-autopilot-seed` (Startwert des Zufalls, Vorgabe 1), `-load`, `-snapshot`, `-snapshot-tick`, `-snapshot-dir` (Schnappschüsse), `-speed`, `-showcase`, `-showcase-window`, `-showcase-speed`, `-showcase-sound`, `-showcase-hold`, `-showcase-record` (Zusehen und Video).
  Grund: ein gewöhnlicher Start darf nicht unsichtbar laufen, sich selbst beenden, sich selbst spielen, Dateien überschreiben, bei einem alten Stand beginnen oder im Zeitraffer ohne Ton laufen.
- "Play" speichert beides, startet `re-silver.exe` (sonst `silver.exe`) mit der Kommandozeile aus `build_command_line` (`launcher/launcher_logic.*`, Tests `launcher_command_line`, `launcher_arguments_survive`) und schließt sich.

- **Every game started from the launcher has a window** (SIL-6035). `-background` and `-headless` are no controls: Play would start a game nobody sees, the launcher closes itself, and only Task Manager ends the game. They stay on the command line of `re-silver.exe`, are dropped from "More switches" (also when saving), and stand as exceptions in `kOtherSwitches`. `-shot`, `-quit`, `-quit-tick`, `-input` and `-showcase-record` hide the game on the command line too, but not from the launcher: Play sets `SILVER_BACKGROUND=0` (`quiet::stay_visible`, decided in `hides_window`, `engine/platform/start_mode.*`). A launcher that itself runs with `-background` still starts a hidden game (tests). Tests `launcher_never_hides_the_game`, `start_mode_hides_window`.

## Bedienelemente

| Reiter | Element | Wirkung |
|---|---|---|
| Game | Silver folder, Browse | `-data`, Prüfung wie im Setup (`check_game_dir`) |
| Game | Skip the intro movies | `skip_intro` in silver.ini (Vorgabe an) |
| Game | Original mode | `original_mode` in silver.ini: Speichern nur beim Chronisten, Startfilme laufen, klassische Steuerung; die eigenen Werte bleiben gespeichert (Karte 3520, `Settings::save_allowed`, `intro_skipped`, `modern_controls`). `-controls` und `-skipintro` auf der Kommandozeile gehen vor |
| Game | Allow saving anywhere | `save_anywhere` |
| Game | Energy bars, Auto weapon change, Pie menu closes, Left hand mouse, Dialogue, Brightness | die Optionen aus dem Handbuch S. 5 (silver.ini) |
| Graphics | Window mode (Fenster, randlos, Vollbild mit Moduswechsel) | `fullscreen`, `fullscreen_exclusive` |
| Graphics | Window size, whole-number scaling, blurred borders | `window_scale`, `integer_scale`, `borders` |
| Graphics | Resolution: "Automatic", die Bildschirmmodi ab 640x480 (`EnumDisplaySettings`) oder frei getippt (`2560x1080`) | `width`, `height` (0 = automatisch) |
| Graphics | Picture aspect (4:3, 16:9, 16:10) and sharp figures (off, automatic, 2x to 4x) | `aspect`, `sharp` |
| Graphics | Output (GDI, Direct3D 9) and scaling (sharp pixels, smooth: Direct3D 9 only) | `renderer`, `filter` |
| Controls | Classic oder Modern | `controls` |
| Controls | Menu key (Auswahlfeld: F4, F9 bis F12, Insert, Home, End, Pause) | `menu_key` in silver.ini, Vorgabe F10: Taste des internen Menüs im Spiel (`docs/module-ablauf.md`, Abschnitt Internes Menü); Esc bleibt das Spielmenü des Originals. Die Liste ist genau die Menge, die das Menü selbst beim Binden annimmt, eine dort gebundene Taste geht also nie beim Speichern verloren |
| Sound | Effects, Music, Speech | Lautstärken 0 bis 100 |
| Mods | Liste aller Ordner unter `mods\` neben der Exe, Haken je Mod, Move up/down, Reload | `mods\load_order.txt` (ein Ordner je Zeile, oben gewinnt, `# <ordner>` aus), geschrieben von "Save" und "Play" über `mods::save_load_order` (`engine/mods/mod_set.h`, Tests `mods_scan_and_save`, `mods_load_order_format`). Es gibt keine ini-Einstellung und keinen Schalter dafür, ein neuer Mod-Ordner erscheint in der Liste, ohne dass die Engine geändert wird. Gelesen werden `mod.ini` (Name, Version, Autor, Beschreibung) und die Konflikte (zwei angehakte Mods mit derselben Datei, wie sie die Engine beim Start berechnet, über `ModSet::build` mit den noch nicht gespeicherten Haken); Mods mit zu neuer `min_engine` oder `api` stehen rot als "Not loadable" mit dem Grund darunter ("needs Lua API 2 (this is 1)"). Im Original-Modus (Reiter Game) ist die Liste grau, die Knöpfe sind aus und ein Hinweis steht unter "Conflicts": die Engine lädt dann keine Mods (`docs/modding.md`) |
| Developer | Developer tabs in the in-game menu | `developer_tabs` in silver.ini: der Reiter Dev im internen Menü (Kampfbot, Autopilot); nie im Original-Modus, auch mit Haken nicht |
| Developer | Haken | `-mute` |
| Developer | Eingabe und Aufnahme | `-input`, `-shot`, `-shot-at`, `-quit`, `-shot-tick`, `-quit-tick`, `-speed`, `-scale`, `-controls` |
| Developer | Schnappschüsse und Ablage | `-snapshot-tick`, `-load`, `-snapshot`, `-snapshot-dir`, `-saves`, `-ini` |
| Developer | More switches | angehängt, ohne `-background` und `-headless` |
| Start state | Room, Start in the game | `-game gebiet/raum` bzw. `-game` statt des Spielablaufs (Raum nur aus Buchstaben, Ziffern, `_`) |
| Start state | Startzustand | `-arrive`, `-state`, `-hero`, `-enemy`, `-item`, `-equip`, `-gold`, `-drop`, `-orbs`, `-orb-level`, `-magic-modern` (Listen durch Leerzeichen getrennt) |
| Playthrough | Haken | `-combat-bot`, `-autopilot` |
| Playthrough | Random seed | `-autopilot-seed`: Startwert des Zufalls für `-autopilot` und `-showcase` (Vorgabe 1), Einmal-Schalter |
| Playthrough | Run from / to | `-autopilot-from <abschnitt>`, `-autopilot-to <abschnitt>`, `-autopilot-saves <ordner>`: nur für `-showcase`, der Lauf beginnt beim Spielstand des Abschnitts davor und hört nach `to` auf (`docs/durchspielen.md`), Einmal-Schalter |
| Playthrough | Zusehen | `-showcase`, `-showcase-sound`, `-showcase-hold`, `-showcase-window` (x,y,b,h), `-showcase-speed`, `-showcase-record` (MP4-Datei), `-showcase-tempo` (Videogeschwindigkeit): der Durchspiel-Lauf im Fenster oder als Video (`docs/durchspielen.md`). Mit `-showcase` gehen nur Spielordner, `-mute`, `-shot`, `-shot-tick`, `-quit`, `-quit-tick`, die `-autopilot-*` und die `-showcase-*` Schalter mit (Test `launcher_command_line`) |

Was die Schalter tun: `docs/module-ablauf.md` und `app/game_shell.h`.

## Neuer Schalter, neue Einstellung

- Startschalter: eine Zeile in `kDevSwitches` (`launcher/launcher_logic.cpp`). Feld, `launcher.ini` und Kommandozeile entstehen daraus. Gilt er nur für einen Lauf, bekommt die Zeile am Ende `true` (`DevSwitch::once`) und der Test seinen Namen.
- Einstellung in silver.ini: Element in `launcher/launcher.cpp` (`build_controls`, `settings_to_controls`, `controls_to_settings`) und Zeile in `kIniKeys`. Hat sie eine Zeile im internen Menü, kommt sie zusätzlich in die Tabelle `engine/game/settings_menu.cpp` (Test `menu_settings_roundtrip` prüft Schlüssel, Vorgaben und Werte gegen `Settings`).
- Umgebungsvariablen sind keine Startschalter und brauchen kein Feld: `SILVER_BACKGROUND` (setzen `-shot`, `-quit`, `-input`, `-headless`, `-background`; `0` setzt der Launcher) und `SILVER_MENU_TEST` (nur Tests: lässt das interne Menü im Hintergrundmodus zu, `docs/module-ablauf.md`). Der Test `launcher_covers_engine` sieht nur `== "-name"` und `key == "..."`, `launcher_one_shot_switches` nur `kDevSwitches`, beide bleiben davon unberührt.
- Der Test `launcher_covers_engine` liest alle `== "-name"` in `app/*.cpp` und alle `key == "..."` in `engine/game/settings.cpp` und wird rot, wenn etwas weder ein Bedienelement noch eine Ausnahme mit Grund hat (Betrachter-Modi, vorbereitete Schlüssel ohne Wirkung). Gegenprobe im selben Test.

Noch ohne Bedienelement, weil es die Einstellung in der Engine noch nicht gibt: Auflösung (in `Settings` nur vorbereitet), Filter. Das Seitenverhältnis steht auf dem Reiter Grafik (`docs/module-anzeige.md`, Breitbild).

## Prüfen

`re-silver-launcher.exe -background -select <0..7> -shot bild.bmp -quit 1.5` öffnet das Fenster außerhalb des Bildschirms ohne Fokus und Taskleistenknopf, nimmt den Inhalt per `PrintWindow` auf und beendet sich. Reiter: 0 Game, 1 Graphics, 2 Controls, 3 Sound, 4 Mods, 5 Developer, 6 Start state, 7 Playthrough. Der Test `launcher_layout` (`tests/test_launcher_layout.cpp`) startet den Launcher außerhalb des Bildschirms und wird rot, wenn auf einem Reiter ein Bedienelement aus dem Reiterfeld ragt, ein anderes verdeckt, sein Text abgeschnitten ist oder die Reiter nicht in eine Zeile passen (SIL-5951). Bilder: `docs/images/launcher.jpg` (Reiter Grafik, `tools/shots.ps1`) und `docs/images/launcher-mods.png` (Reiter Mods, aufgenommen mit einem Beispielordner `mods\` neben dem Launcher: ein Lua-Mod, zwei Datenmods mit gleicher Datei, einer mit zu neuer `api`, einer ohne Haken). Die Reihenfolge-Knöpfe und der Original-Modus wurden mit Fensternachrichten an das unsichtbare Fenster geprüft (Knopf "Move down", Haken "Original mode": Reihenfolge ändert sich, Knöpfe grau, Hinweis steht da). `-play` löst "Play" selbst aus.

## Offen

Mods aus einer .zip installieren (wie in re-sacredgold; bisher kopiert man den Ordner von Hand nach `mods\`), Prüfung der gewählten Fassung mit Hinweis auf bekannte Hashes über den Text hinaus, gestaltetes Fenster mit Kopfbild aus den Spieldaten, deutsche Beschriftung. Auf XP nicht geprüft (XP-Testrechner nicht verfügbar).
