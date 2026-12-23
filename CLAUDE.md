# re-silver

Eigene Engine für Silver (Spiral House / Infogrames, 1999) in C++, läuft bis hinunter auf Windows XP. Sie liest die Original-Spieldaten und baut das Spiel nach: kein Code aus der Original-Exe, keine Hooks, keine Original-DLLs. Altes Ziel aus dem README: offene Silver-Engine wie KeeperFX.

Lokales (Rechner, Pfade, Board, Testrechner, gemeinsames Handbuch) steht in `CLAUDE.local.md`, die nicht eingecheckt wird.

## Regeln

- Basisbranch `master`, direkt darauf arbeiten, nur eigene Dateien per Pfad committen (`git add <pfade>`). Gerade History: keine Merge-Commits, Zweige vorher rebasen. Pushen erst am Ende einer Welle, nicht jeden Commit einzeln.
- Alles Eingecheckte ist öffentlich, auch `CLAUDE.md` und die ganze History. Nie Zugangsdaten, Tokens, Rechnernamen, lokale Pfade oder interne Adressen einchecken; was nicht öffentlich sein soll, liegt unter `.local/` (gitignored) oder in `CLAUDE.local.md`, Rechnerangaben in `.local/machine.json` (Vorlage `tools/machine.example.json`).
- README, LICENSE (Apache-2.0), NOTICE und THIRD_PARTY.md sind englisch und öffentlich, `docs/` bleibt deutsch (echte Umlaute, keine Em-Dashes), jede Aussage mit Beleg.
- Nie einchecken: Spieldateien, Exes, DLLs, Speicherabbilder, Ghidra-Projektordner, Zugangsdaten. `.gitignore` deckt `.local/` ab, vor jedem Commit `git status` prüfen.
- Fremden Code nur lesen, nichts kopieren (silvie ist GPL-3.0, silver-sct ohne Lizenz). Formatwissen sauber nachbauen, Herkunft im Code-Kommentar oder in `docs/` nennen. Nichts aus fremden Klonen ausführen (silver-sct enthält Exes).
- Belegt (an echten Dateien geprüft, steht im Test) und vermutet immer trennen.
- Python nur über `uv run --no-project python -I`.
- Pfade sind `std::string` in der Codepage des Prozesses (UTF-8 ab Windows 10 1903, `app/utf8.manifest`): nie zeichenweise in `std::wstring` wandeln, `launcher.ini` nur nach `setup::make_unicode_ini` schreiben. Tests `unicode_path_*`, Beleg `docs/launcher.md`.
- Eigene sichtbare Texte nur über `engine/ui/own_text.cpp` (deutsch und englisch, Sprache aus `silver/language`); Tests `own_text_*`, Beleg `docs/module-oberflaeche.md`.
- silver.exe, Launcher und Setup nie direkt starten, auch nicht zum Ausprobieren im Terminal: immer über `tools/hidden.py`. Neue Fenster, Meldungen und Dialoge nur über `engine/platform/quiet.h` (Test `quiet_windows_and_starts`).

## Pfade

| | |
|---|---|
| Spieldaten (nur lesen) | eigene GOG-Fassung 1.23 deutsch (Build 22789), Ordner steht als `game_dir` in `.local/machine.json`, wird nicht kopiert |
| Doku-Index | `docs/README.md` (eine Zeile je Datei; ein Thema je Datei, unter etwa 300 Zeilen) |
| Plan, Quellen, Formate | `docs/xp-build.md`, Formate `docs/formate.md` |
| Engine | `engine/` (Bibliothek: `core`, `assets`, `gfx`, `platform`), `app/` (silver.exe), `tests/` (silver_test.exe) |
| Bauen und testen | `pwsh -File tools/build.ps1` (CMake, VS 2022, `-A Win32 -T v141_xp`) → `.local/bin/`, danach läuft der Test gegen `game_dir` |
| macOS (nativ, SDL2) | `sh tools/build-mac.sh -t` (clang, `brew install cmake sdl2`) → `.local/bin-mac/`, Aufbau und Stand `docs/macos.md`. Spieldaten wie oben, aber `fixed.pal` und `silver.exe` müssen neben `silver/` liegen. Plattformcode nur in `*_sdl`, `*_posix` (dünne Adapter auf `anvil::sdl`); `engine/platform/os.h` reicht unter Windows `windows.h` durch, der Windows-Pfad bleibt unverändert (vor dem Push auf Windows bauen) |
| Gemeinsamer Code | anvil (`github.com/maluramichael/anvil`, Log, Testrahmen, Skalierung, SDL-Schicht), per FetchContent auf festem Tag `vX.Y.Z` in `CMakeLists.txt`, nie auf master; Tag heben mit `uv run --no-project python -I tools/anvil_bump.py --to latest --cmd "sh tools/build-mac.sh -t"` (Windows: `--cmd "pwsh -File tools/build.ps1"`, ohne `--cmd` läuft nur ctest und das Spiel hat keins), lokal live mit `-DFETCHCONTENT_SOURCE_DIR_ANVIL=<pfad>` (macOS: `ANVIL_DIR=<pfad> sh tools/build-mac.sh -t`). Nichts davon im Repo ändern, Änderungen gehören nach anvil |
| Release für Tester | `pwsh -File tools/release.ps1 -Version x.y.z -DryRun`, dann ohne `-DryRun`: setzt das Tag `vx.y.z` und pusht es; `.github/workflows/build.yml` baut das Setup und legt das Release an (Text `tools/release-notes.md`, englisch). Lokal derselbe Build: `pwsh -File tools/build-setup.ps1 [-Full]`. Nach jeder großen Welle |
| Starten | `uv run --no-project python -I tools/hidden.py --timeout 60 .local/bin/silver.exe -data "<game_dir>" -room gno/boilarea -shot bild.bmp -shot-at 2 -quit 4`; sichtbar nur zum Anspielen von Hand: `tools/try.ps1` |
| Eigene ältere Funde | `classes/silver.CT`, `classes/silver.reclass` (Speicher der Original-Exe), `patches/window_mode` (d3d9-Proxy 2018) |

## Original: das Ghidra-Repo

Die Analyse der Original-Exe liegt im eigenen privaten Repo `re-silver-ghidra`, geklont neben diesem (Adresse in der Wissensbasis, Scope `re-silver`). Stand und Befehle: `docs/ghidra.md`.

- Bevor du vermutest, wie das Original etwas macht: dort nachsehen (`uv run tools/ghidra.py find <0xAdresse|Name>`).
- Neue Funde sofort zurückschreiben (`tools/ghidra.py name` / `comment`, Strukturen in `types/`, Vermutungen mit `assumption:`), dann mit Adresse in `docs/` hier festhalten.
- Nie hier einchecken: Ghidra-Projekte oder Archive (`*.gpr`, `*.rep`, `*.gar`), Decompilat, Spieldateien.

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

Rules:
- For codebase questions, first run `graphify query "<question>"` when graphify-out/graph.json exists. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
