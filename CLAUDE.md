# re-silver

Eigene Engine für Silver (Spiral House / Infogrames, 1999) in C++, nur für Windows XP (usagi). Sie liest die Original-Spieldaten und baut das Spiel nach: kein Code aus der Original-Exe, keine Hooks, keine Original-DLLs. Vorbild für Aufbau und Arbeitsweise ist `D:/development/projects/re/re-gruntz` (CLAUDE.md, docs/xp-build.md, CMakeLists.txt, engine/, tools/), altes Ziel aus dem README: offene Silver-Engine wie KeeperFX. Tickets: Kanboard-Board "RE Silver" (#68), Karte #3279.

## Regeln

- Hauptrepo auf vault (`git@vault:maluramichael/re-silver.git`), Basisbranch `master`, direkt darauf arbeiten, nur eigene Dateien per Pfad committen (`git add <pfade>`), pushen nach vault ist Auslieferung. Das Repo enthält die GitHub-History bis `7367e56`.
- Öffentlich ist `github.com/maluramichael/re-silver` (seit 2018, Apache-2.0, Remote `github`). Veröffentlicht wird nur über `pwsh -File tools/publish-public.ps1` (erst `-DryRun`): ein bereinigter Snapshot-Commit obendrauf auf die bestehende GitHub-History, nie Force-Push, nie direkt nach `github` pushen. Draußen bleiben `CLAUDE.md`, `.claude/` und `tools/public/deny.txt` (`tools/public/exclude.txt`); alles andere muss frei von privaten Angaben sein: keine IPs, Rechnernamen, Pfade unter `C:/Users` oder `D:/development`, vault-Pfade, Kartennummern. Rechnerangaben gehören in `.local/machine.json` (Vorlage `tools/machine.example.json`), in Dokus allgemein schreiben ("XP-Testrechner", "Entwicklungsrechner"). Die Sperrliste `tools/public/deny.txt` hält den Push an, wenn doch etwas durchrutscht.
- README, LICENSE (Apache-2.0, bleibt) und THIRD_PARTY.md sind englisch und öffentlich, `docs/` bleibt deutsch (echte Umlaute, keine Em-Dashes), jede Aussage mit Beleg.
- Nie einchecken: Spieldateien, Exes, DLLs, Speicherabbilder, Ghidra-Projektordner, Zugangsdaten. `.gitignore` deckt `.local/` ab, vor jedem Commit `git status` prüfen.
- Fremden Code nur lesen, nichts kopieren (silvie ist GPL-3.0, silver-sct ohne Lizenz). Formatwissen sauber nachbauen, Herkunft im Code-Kommentar oder in `docs/` nennen. Nichts aus fremden Klonen ausführen (silver-sct enthält Exes). Klone nach `D:/development/projects/_extern/`.
- Belegt (an echten Dateien geprüft, steht im Test) und vermutet immer trennen.
- Andere Repos nur lesen (re-gruntz, re-nfsu, xp-gamefixes, `D:/development/projects/re/silver`): dort arbeiten andere Sessions.
- Python nur über `uv run --no-project python -I`.
- Falle auf beast: Bash läuft über einen rtk-Hook, der Backslashes in Heredocs auswertet (`\b` wird Steuerzeichen). Windows-Pfade mit Vorwärtsschrägstrichen schreiben oder Dateien mit dem Write-Werkzeug anlegen.

## Pfade

| | |
|---|---|
| Spieldaten (nur lesen) | beast: GOG-Fassung 1.23 deutsch (Build 22789), von Michael installiert nach `C:/GOG Games/Silver` (02.12.2026, 10.284 Dateien, 1,63 GB). Steht als `game_dir` in `.local/machine.json`, wird nicht kopiert. Installer liegt auf vault unter `/tank/games/gog/silver/` (`setup_silver_1.23_(german)_(22789).exe` plus `-1.bin`), Michael erlaubt das Kopieren |
| Plan, Quellen, Formate | `docs/xp-build.md`, Formate `docs/formate.md` |
| Engine | `engine/` (Bibliothek: `core`, `assets`, `gfx`, `platform`), `app/` (silver.exe), `tests/` (silver_test.exe) |
| Bauen und testen | `pwsh -File tools/build.ps1` (CMake, VS 2022, `-A Win32 -T v141_xp`) → `.local/bin/`, danach läuft der Test gegen `game_dir` |
| Release für Tester | `pwsh -File tools/release.ps1 -Version x.y.z -Notes "- ..." -DryRun`, dann ohne `-DryRun`: baut das Setup mit Version, testet, GitHub-Snapshot, Release `vx.y.z` mit `re-silver-setup.exe`. Text: `tools/release-notes.md` plus `-Notes` (englisch). Nach jeder großen Welle (Michael 5.12.2026) |
| Starten | `.local/bin/silver.exe -data "C:/GOG Games/Silver" -room gno/boilarea [-shot bild.bmp -shot-at 2 -quit 4]` |
| Auf usagi starten | `pwsh -File tools/run-xp.ps1 ["-ExtraArgs:-room gno/boilarea"]` (Lock, Exe als `re-silver.exe` nach `C:/Games/Silver`, Bilder, räumt ab; Angaben aus `.local/machine.json`). Silver muss dort vorher installiert sein (Skill `retro-install-usagi`) |
| Rechnerangaben | `.local/machine.json` (gitignored): `game_dir`, xpctl-Pfad, usagi-Adresse, Lock `private-re-silver`, Bilderordner, Identität für GitHub-Snapshots |
| Fremde Quellen | `D:/development/projects/_extern/silvie` (GPL-3.0, nur Formatwissen), `silver-sct` (ohne Lizenz, nur lesen), `silver-reverse-engineering-presentation` (Michaels Vortrag) |
| Eigene ältere Funde | `classes/silver.CT`, `classes/silver.reclass` (Speicher der Original-Exe), `patches/window_mode` (d3d9-Proxy 2018), `D:/development/projects/re/silver` (SDL2-Proxy und Ghidra-Notizen zur GOG-Exe, anderes Repo) |
| Screenshots | `~/.claude/screenshots/re-silver/3279/` |
| usagi (XP) | Michael 02.12.2026: usagi ist die nächsten Wochen in der Werkstatt, nicht darauf testen; bis dahin nur auf beast mit `-shot` prüfen. Sonst: vor jedem Start `uv run --no-project D:/development/projects/homelab/xpctl/client/xpctl.py --host 192.168.2.20 lock private-re-silver --minutes <n>`, danach `unlock`. Exit 1 heißt belegt: offline weiterarbeiten. |
