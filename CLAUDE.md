# re-silver

Eigene Engine für Silver (Spiral House / Infogrames, 1999) in C++, nur für Windows XP (XP-Testrechner). Sie liest die Original-Spieldaten und baut das Spiel nach: kein Code aus der Original-Exe, keine Hooks, keine Original-DLLs. Vorbild für Aufbau und Arbeitsweise ist `../re-gruntz` (CLAUDE.md, docs/xp-build.md, CMakeLists.txt, engine/, tools/), altes Ziel aus dem README: offene Silver-Engine wie KeeperFX. Tickets: Kanboard-Board "RE Silver" (#68), Karte #3279.

## Regeln

- Remote `origin` mit zwei Push-Adressen: server (`git@server:maluramichael/re-silver.git`) zuerst, dann GitHub (`github.com/maluramichael/re-silver`, seit 2018, Apache-2.0). Ein `git push` liefert an beide aus. Basisbranch `master`, direkt darauf arbeiten, nur eigene Dateien per Pfad committen (`git add <pfade>`). Pushen erst am Ende einer Welle oder Karte, nicht jeden Commit einzeln. Kein Force-Push (der einmalige Umstieg von Snapshots auf die normale History war am 05.12.2026, Karte #3339).
- Alles Eingecheckte ist öffentlich, auch `CLAUDE.md` und die ganze History (05.12.2026: Interna wie Rechnernamen, Pfade und Kartennummern dürfen raus). Nie Zugangsdaten oder Tokens einchecken; was nicht öffentlich sein soll, liegt unter `.local/` (gitignored), Rechnerangaben in `.local/machine.json` (Vorlage `tools/machine.example.json`). Regeln für alle Nachbauten: `../re-playbook/HANDBUCH.md` Abschnitt 15.
- README, LICENSE (Apache-2.0, bleibt) und THIRD_PARTY.md sind englisch und öffentlich, `docs/` bleibt deutsch (echte Umlaute, keine Em-Dashes), jede Aussage mit Beleg.
- Nie einchecken: Spieldateien, Exes, DLLs, Speicherabbilder, Ghidra-Projektordner, Zugangsdaten. `.gitignore` deckt `.local/` ab, vor jedem Commit `git status` prüfen.
- Fremden Code nur lesen, nichts kopieren (silvie ist GPL-3.0, silver-sct ohne Lizenz). Formatwissen sauber nachbauen, Herkunft im Code-Kommentar oder in `docs/` nennen. Nichts aus fremden Klonen ausführen (silver-sct enthält Exes). Klone nach `../_extern/`.
- Belegt (an echten Dateien geprüft, steht im Test) und vermutet immer trennen.
- Andere Repos nur lesen (re-gruntz, re-nfsu, xp-gamefixes, `../silver`): dort arbeiten andere Sessions.
- Python nur über `uv run --no-project python -I`.
- Falle auf Build-Rechner: Bash läuft über einen rtk-Hook, der Backslashes in Heredocs auswertet (`\b` wird Steuerzeichen). Windows-Pfade mit Vorwärtsschrägstrichen schreiben oder Dateien mit dem Write-Werkzeug anlegen.

## Pfade

| | |
|---|---|
| Spieldaten (nur lesen) | Build-Rechner: GOG-Fassung 1.23 deutsch (Build 22789), von der Autor installiert nach `C:/GOG Games/Silver` (02.12.2026, 10.284 Dateien, 1,63 GB). Steht als `game_dir` in `.local/machine.json`, wird nicht kopiert. Installer liegt auf server unter `/tank/games/gog/silver/` (`setup_silver_1.23_(german)_(22789).exe` plus `-1.bin`), der Autor erlaubt das Kopieren |
| Plan, Quellen, Formate | `docs/xp-build.md`, Formate `docs/formate.md` |
| Engine | `engine/` (Bibliothek: `core`, `assets`, `gfx`, `platform`), `app/` (silver.exe), `tests/` (silver_test.exe) |
| Bauen und testen | `pwsh -File tools/build.ps1` (CMake, VS 2022, `-A Win32 -T v141_xp`) → `.local/bin/`, danach läuft der Test gegen `game_dir` |
| Release für Tester | `pwsh -File tools/release.ps1 -Version x.y.z -DryRun`, dann ohne `-DryRun`: setzt das Tag `vx.y.z` und pusht es; `.github/workflows/build.yml` baut das Setup und legt das Release an (Text `tools/release-notes.md`, englisch). Lokal derselbe Build: `pwsh -File tools/build-setup.ps1 [-Full]`. Nach jeder großen Welle (5.12.2026) |
| Starten | `.local/bin/silver.exe -data "C:/GOG Games/Silver" -room gno/boilarea [-shot bild.bmp -shot-at 2 -quit 4]` |
| Auf XP-Testrechner starten | `pwsh -File tools/run-xp.ps1 ["-ExtraArgs:-room gno/boilarea"]` (Lock, Exe als `re-silver.exe` nach `C:/Games/Silver`, Bilder, räumt ab; Angaben aus `.local/machine.json`). Silver muss dort vorher installiert sein (Skill `retro-install-XP-Testrechner`) |
| Rechnerangaben | `.local/machine.json` (gitignored): `game_dir`, xpctl-Pfad, XP-Testrechner-Adresse, Lock `re-silver`, Bilderordner |
| Fremde Quellen | `../_extern/silvie` (GPL-3.0, nur Formatwissen), `silver-sct` (ohne Lizenz, nur lesen), `silver-reverse-engineering-presentation` (des Autors Vortrag) |
| Eigene ältere Funde | `classes/silver.CT`, `classes/silver.reclass` (Speicher der Original-Exe), `patches/window_mode` (d3d9-Proxy 2018), `../silver` (SDL2-Proxy und Ghidra-Notizen zur GOG-Exe, anderes Repo) |
| Screenshots | `~/.claude/screenshots/re-silver/3279/` |
| XP-Testrechner (XP) | der Autor 02.12.2026: XP-Testrechner ist die nächsten Wochen in der Werkstatt, nicht darauf testen; bis dahin nur auf Build-Rechner mit `-shot` prüfen. Sonst: vor jedem Start `uv run --no-project <xpctl> --host <xp-testrechner> lock re-silver --minutes <n>`, danach `unlock`. Exit 1 heißt belegt: offline weiterarbeiten. |

## Playbook (gemeinsames Handbuch aller re-Projekte, der Autor, 06.12.2026)

Gemeinsames Handbuch und Vorlagen für alle re-Projekte: `../re-playbook` (`HANDBUCH.md`, `templates/`). Es ist die Quelle der Wahrheit für Renderer, Auflösung und Skalierung, Fenster und Alt+Enter, Maus, Launcher, Installer, CI, Icons, Hintergrundmodus, Tests, Orakel und Filme. Vor Arbeit an so einem Thema den Abschnitt lesen: `pwsh -File ../re-playbook/tools/handbuch.ps1 <Nummer oder Stichwort>` (ohne Argument die Abschnittsliste). Etwas Grundsätzliches, das besser gelöst ist als im Handbuch, als Datei nach `../re-playbook/.inbox/` legen (`<JJJJMMTT-HHMM>-<projekt>-<thema>.md`: was, wo gebaut mit Commit, warum, offen). Die Session `private-re-playbook` ordnet es ein und meldet Widersprüche.

## graphify

This project has a knowledge graph at graphify-out/ with god nodes, community structure, and cross-file relationships.

Rules:
- For codebase questions, first run `graphify query "<question>"` when graphify-out/graph.json exists. Use `graphify path "<A>" "<B>"` for relationships and `graphify explain "<concept>"` for focused concepts. These return a scoped subgraph, usually much smaller than GRAPH_REPORT.md or raw grep output.
- If graphify-out/wiki/index.md exists, use it for broad navigation instead of raw source browsing.
- Read graphify-out/GRAPH_REPORT.md only for broad architecture review or when query/path/explain do not surface enough context.
- After modifying code, run `graphify update .` to keep the graph current (AST-only, no API cost).
