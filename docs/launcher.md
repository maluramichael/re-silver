# Launcher

Stand 06.12.2026. `re-silver-launcher.exe` (Quelle `launcher/`) ist das Fenster, in dem man Haken setzt, statt Schalter auf der Kommandozeile zu tippen (Vorgabe:re-playbook Abschnitt 11). Das Setup legt ihn neben `re-silver.exe` ab, die Verknüpfungen im Startmenü und auf dem Desktop zeigen auf ihn. Er läuft ohne Adminrechte, Win32 mit Common Controls 6, v141_xp, statische Runtime.

## Wohin er schreibt

- Spieleinstellungen: `silver.ini` neben der Exe, mit demselben Code wie die Engine (`engine/game/settings.*`, `load_settings`, `save_settings`). Unbekannte Schlüssel bleiben dabei nicht erhalten (die Engine schreibt die Datei neu), bekannte werden nie verändert, ohne dass man "Save" oder "Play" drückt.
- Spielordner und Startschalter: `launcher.ini` neben der Exe, Abschnitt `[launcher]`: `game`, `room`, `new_game`, `extra` und je Schalter der Schlüssel aus `kDevSwitches`. Fehlt der Spielordner, sucht er die GOG-Installation in der Registry.
- "Play" speichert beides, startet `re-silver.exe` (sonst `silver.exe`) mit der Kommandozeile aus `build_command_line` (`launcher/launcher_logic.*`, Tests `launcher_command_line`, `launcher_arguments_survive`) und schließt sich.

## Bedienelemente

| Reiter | Element | Wirkung |
|---|---|---|
| Game | Silver folder, Browse | `-data`, Prüfung wie im Setup (`check_game_dir`) |
| Game | Skip the intro movies | `skipintro` in silver.ini (Vorgabe an) |
| Game | Allow saving anywhere | `speichern_ueberall` |
| Game | Energy bars, Auto weapon change, Pie menu closes, Left hand mouse, Dialogue, Brightness | die Optionen aus dem Handbuch S. 5 (silver.ini) |
| Graphics | Window mode (Fenster, randlos, Vollbild mit Moduswechsel) | `fullscreen`, `fullscreen_exclusive` |
| Graphics | Window size, whole-number scaling, blurred borders | `window_scale`, `integer_scaling`, `blur_borders` |
| Controls | Classic oder Modern | `steuerung` |
| Sound | Effects, Music, Speech | Lautstärken 0 bis 100 |
| Developer | Haken | `-combat-bot`, `-autopilot`, `-mute`, `-background`, `-headless` |
| Developer | Eingabe und Aufnahme | `-input`, `-shot`, `-shot-at`, `-quit`, `-shot-tick`, `-quit-tick`, `-speed`, `-scale`, `-controls` |
| Developer | Schnappschüsse und Ablage | `-snapshot-tick`, `-load`, `-snapshot`, `-snapshot-dir`, `-saves`, `-ini` |
| Developer | More switches | unverändert angehängt |
| Start state | Room, Start in the game | `-game gebiet/raum` bzw. `-game` statt des Spielablaufs (Raum nur aus Buchstaben, Ziffern, `_`) |
| Start state | Startzustand | `-arrive`, `-state`, `-hero`, `-enemy`, `-item`, `-equip`, `-gold`, `-drop`, `-orbs`, `-orb-level`, `-magic-modern` (Listen durch Leerzeichen getrennt) |

Was die Schalter tun: `docs/module-ablauf.md` und `app/game_shell.h`.

## Neuer Schalter, neue Einstellung

- Startschalter: eine Zeile in `kDevSwitches` (`launcher/launcher_logic.cpp`). Feld, `launcher.ini` und Kommandozeile entstehen daraus.
- Einstellung in silver.ini: Element in `launcher/launcher.cpp` (`build_controls`, `settings_to_controls`, `controls_to_settings`) und Zeile in `kIniKeys`.
- Der Test `launcher_covers_engine` liest alle `== "-name"` in `app/*.cpp` und alle `key == "..."` in `engine/game/settings.cpp` und wird rot, wenn etwas weder ein Bedienelement noch eine Ausnahme mit Grund hat (Betrachter-Modi, vorbereitete Schlüssel ohne Wirkung). Gegenprobe im selben Test.

Noch ohne Bedienelement, weil es die Einstellung in der Engine noch nicht gibt: Original-Modus (alle Abweichungen vom Original aus), Auflösung und Seitenverhältnis (in `Settings` nur vorbereitet), Filter, Mods.

## Prüfen

`re-silver-launcher.exe -background -select <0..5> -shot bild.bmp -quit 1.5` öffnet das Fenster außerhalb des Bildschirms ohne Fokus und Taskleistenknopf, nimmt den Inhalt per `PrintWindow` auf und beendet sich. Bilder: `docs/images/launcher-*.png`. `-play` löst "Play" selbst aus.

## Offen

Mods (keine Mod-Schnittstelle in der Engine), Prüfung der gewählten Fassung mit Hinweis auf bekannte Hashes über den Text hinaus, gestaltetes Fenster mit Kopfbild aus den Spieldaten, deutsche Beschriftung. Auf XP nicht geprüft (XP-Testrechner in der Werkstatt).
