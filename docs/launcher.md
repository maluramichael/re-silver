# Launcher

Stand 06.12.2026. `re-silver-launcher.exe` (Quelle `launcher/`) ist das Fenster, in dem man Haken setzt, statt Schalter auf der Kommandozeile zu tippen (Vorgabe:re-playbook Abschnitt 11). Das Setup legt ihn neben `re-silver.exe` ab, die Verknüpfungen im Startmenü und auf dem Desktop zeigen auf ihn. Er läuft ohne Adminrechte, Win32 mit Common Controls 6, v141_xp, statische Runtime.

## Wohin er schreibt

- Spieleinstellungen: `silver.ini` neben der Exe, mit demselben Code wie die Engine (`engine/game/settings.*`, `load_settings`, `save_settings`). Unbekannte Schlüssel bleiben dabei nicht erhalten (die Engine schreibt die Datei neu), bekannte werden nie verändert, ohne dass man "Save" oder "Play" drückt.
- Spielordner und Startschalter: `launcher.ini` neben der Exe (Abschnitt `[launcher]`: `game`, `room`, `background`, `mute`, `combat_bot`, `shot`, `shot_at`, `quit`, `extra`). Fehlt der Spielordner, sucht er die GOG-Installation in der Registry.
- "Play" speichert beides, startet `re-silver.exe` (sonst `silver.exe`) mit der Kommandozeile aus `build_command_line` (`launcher/launcher_logic.*`, Test `launcher_command_line`) und schließt sich.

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
| Developer | Hidden run | `-background` (Fenster unsichtbar, kein Ton, silver.ini bleibt unberührt) |
| Developer | No sound, Combat autopilot | `-mute`, `-combat-bot` |
| Developer | Start room | `-game gebiet/raum` statt des Spielablaufs (nur `gebiet/raum` aus Buchstaben, Ziffern, `_`) |
| Developer | Screenshot, at second, Quit after | `-shot`, `-shot-at`, `-quit` |
| Developer | More switches | unverändert angehängt |

Noch ohne Bedienelement, weil es die Einstellung in der Engine noch nicht gibt: Original-Modus (alle Abweichungen vom Original aus), Auflösung und Seitenverhältnis (in `Settings` nur vorbereitet), Filter, Mods. Jede neue Einstellung bekommt hier im selben Commit ihr Element (`launcher/launcher.cpp`, Funktionen `build_controls`, `settings_to_controls`, `controls_to_settings`).

## Prüfen

`re-silver-launcher.exe -background -select <0..4> -shot bild.bmp -quit 1.5` öffnet das Fenster außerhalb des Bildschirms ohne Fokus und Taskleistenknopf, nimmt den Inhalt per `PrintWindow` auf und beendet sich. Bilder: `docs/images/launcher-*.png`. `-play` löst "Play" selbst aus.

## Offen

Mods (keine Mod-Schnittstelle in der Engine), Prüfung der gewählten Fassung mit Hinweis auf bekannte Hashes über den Text hinaus, gestaltetes Fenster mit Kopfbild aus den Spieldaten, deutsche Beschriftung. Auf XP nicht geprüft (XP-Testrechner in der Werkstatt).
