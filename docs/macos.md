# macOS-Build (nativ, SDL2)

Stand 09.12.2026. Die Engine baut auf macOS nativ mit clang (Apple Silicon geprüft), ohne Wine. Der Windows-Pfad (XP, GDI, DirectSound) bleibt unverändert; jede Plattform hat genau eine Umsetzung der Plattformteile, CMake wählt sie.

## Bauen und starten

```
brew install cmake sdl2
sh tools/build-mac.sh -t        # baut nach .local/bin-mac und lässt silver_test laufen
.local/bin-mac/silver -shell -data <spielordner>
```

Das erste Konfigurieren lädt anvil (gemeinsamer Code, fester Tag in `CMakeLists.txt`) von GitHub und braucht Netz. Gegen einen lokalen anvil-Checkout: `ANVIL_DIR=<pfad> sh tools/build-mac.sh -t` (setzt `FETCHCONTENT_SOURCE_DIR_ANVIL`).

Spielordner: GOG-Fassung 1.23 deutsch, der Ordner mit `silver/`, `fixed.pal` und `options.pal`. `silver_test` verlangt dazu `silver.exe` im selben Ordner (liest daraus Texte). Spielstände und `silver.ini` liegen neben dem Programm.

## Aufbau der Plattformschicht

| Teil | Windows | macOS |
|---|---|---|
| Fenster, Eingabe, Bildausgabe | `engine/platform/window.cpp`, dünne Hülle über Anvil `re::win32::Window` und GDI/Direct3D-Ausgabe | `engine/platform/window.cpp`, dünne Hülle über Anvil `re::sdl::Window` (SDL2, Textur, nearest) |
| Tastencodes | Virtual-Keys | `re/os.h` (anvil) nimmt die Werte aus `re/vk.h`, `engine/platform/keys_sdl.h` bildet SDL-Tasten darauf ab: über `re::sdl::vk_from_key`, dazu nach der Lage Tasten, deren Zeichen dort fehlt (Umlaute, Kyrillisch, französische Ziffernreihe). Tests `keys_sdl_*` |
| Ton | `re::win32::AudioOutput` (anvil::win32) | `re::sdl::AudioOutput` (anvil::sdl). `audio_device.cpp` nutzt für beide `re::AudioOutput`, das aus dem Mischer zieht |
| Dateisystem | `re/file.h` (anvil) hinter `core/file.h` | dasselbe, Lesen ohne Rücksicht auf Groß und Klein über `re::native_path` |
| Zeit, Kommandozeile | `re/clock.h` (anvil), `platform/args.cpp` über `re::command_line()` | dieselben, `std::chrono` bzw. `main(argc, argv)` |
| Log, Testrahmen, Speichergrenze | anvil (`anvil::core`, `re_test_main`), Windows-Rahmen | anvil, POSIX-Rahmen (`src/test_main_posix.cpp`, `re::limit_memory`, Watchdog) |

Gemeinsamer Code (`app/`, `game/`, Rest von `engine/`) kennt nur `platform/os.h`, `clock.h`, `args.h`, `window.h`, `core/file.h`. `os.h` ist `re/os.h` (anvil): unter Windows `windows.h`, sonst kleine Gegenstücke (`RECT`, `DWORD`, `VK_*`).

## Eigenheiten

- Alle Größen sind echte Pixel. Auf Retina ist das Fenster in Punkten halb so groß, die Vergrößerung bleibt ganzzahlig.
- Alt+Enter, Option+Enter und Cmd+Enter wechseln Fenster und Vollbild. "Exklusiv" gibt es nicht (kein Wechsel des Bildschirmmodus), es ist randlos.
- Hintergrundmodus (`SILVER_BACKGROUND=1`, von `-shot`, `-quit`, `-headless` gesetzt): Fenster versteckt, kein Dock-Eintrag (`SDL_MAC_BACKGROUND_APP`), kein Ton.
- clang läuft mit `-ffp-contract=off`, damit Gleitkommarechnung nicht durch Fused-Multiply-Add von MSVC x86 abweicht (Belang für den Koop-Gleichlauf, nicht verglichen).
- `long` ist unter macOS 8 Byte breit. Spielstände und Formate nutzen feste Breiten; der Test `silver_test` liest alle Daten und alle Spielstände ohne Fehler.

## Belegt

Voller `silver_test` gegen die GOG-Daten auf dem Mac: 0 Fehler, 0 übersprungen (ohne die Windows-Tests `display`, `launcher`, `setup`, `mem_limit`, die nur Win32 prüfen). `-shell -skipintro` zeigt Film und Hauptmenü im Fenster, Ton öffnet über SDL (0 Aussetzer in 6 s).

## Offen

- Fehlende Plattformtests für Fenster (Fenstermodi, Mausfang) unter macOS.
- Spielstände und Einstellungen in `~/Library/Application Support` statt neben dem Programm, App-Bundle, Signatur.
- Gamepad, VSync.
- Koop mit einem Windows-Rechner (`docs/coop.md`): Zeit und Netz sind portabel, ein gemeinsamer Lauf steht aus.

## Checks before a push

On macOS `.githooks/pre-push` runs `tools/check.sh` in place of `tools/check.py`: clang-format over all files, clang-tidy with the rules of `.clang-tidy` over the changed `.cpp`, a build with AddressSanitizer and its tests without game data, then `tools/sauber.py --gate`. Findings in code that Windows never compiles are counted in `.sauber-basis-posix.json` (`uv run --no-project python -I tools/sauber.py --only tidy --update` writes it). The tools come through `uvx` in fixed versions. `sh tools/check.sh --fix` formats, `--all` lints every file. A tree that passed is not checked twice.

Only Windows and the CI check for leaks, 32 bit and the files that only the Windows build compiles. clang-tidy is 19.1.0.1 here and 19.1.5 in the CI, and a few checks that misfire on macOS are off (`TIDY_OFF` in the script), so the CI can still find something.

## Launcher

Linux baut mit denselben POSIX- und SDL-Teilen ([linux.md](linux.md)).

`re-silver-launcher` is built too, its window comes from SDL. It finds the game in its own folder. The program beside the game data must be called `re-silver`: the data has a folder `silver`.
