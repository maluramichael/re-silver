# Setup für Tester (Stand 4.12.2026)

Anlass: Tester sollen re-silver ausprobieren können, ohne selbst zu bauen. Vorbild war das Setup von re-stta (eigenes Win32-Programm statt Installer-Baukasten, Payload als Ressource, Prüfung der Spielfassung per Hash, Protokoll in `%TEMP%`).

## Was das Setup tut

`re-silver-setup.exe` (Quellen in `setup/`) ist ein kleines Win32-Programm mit einem Dialog, gebaut wie die Engine (v141_xp, statische Runtime, Subsystem 5.01). Es enthält `silver.exe` als Ressource (`RCDATA` 2000), keine Spieldateien.

1. Silver-Ordner: vorbelegt aus dem eigenen Apps-Eintrag (letzte Installation), sonst aus der Registry von GOG (`HKLM\SOFTWARE\GOG.com\Games\1207659041`, Wert `path`; als 32-Bit-Programm landet das unter `WOW6432Node`, belegt auf dem Entwicklungsrechner). "Browse..." wählt einen anderen Ordner.
2. Prüfung (`setup/game_check.cpp`): `fixed.pal`, `silver\levels\menu.raw` und `silver\levels\global\global\global.eng` müssen da sein, sonst "No Silver installation" und Installieren bleibt aus. Danach SHA256 von `silver.exe` und `global.eng` gegen die bekannten Fassungen. Unbekannt: Hinweis mit beiden Hashes im Fenster, Installieren erst nach Rückfrage.
3. Zielordner: Feld "Install re-silver to" mit "Browse..." (Karte 4030, Anlass GitHub-Issue 1). Vorbelegt mit dem Ordner der letzten Installation (`InstallLocation` im Apps-Eintrag), sonst `%LOCALAPPDATA%\Programs\re-silver`. Es muss ein voller Pfad sein (`is_full_path`, Test `setup_target_folder_is_full_path`), sonst Fehlermeldung und nichts wird geschrieben. Der Ordner muss ohne Adminrechte beschreibbar sein (Spielstände, `silver.ini` und Log liegen neben der Exe). Die Deinstallation geht immer an den Ort aus dem Apps-Eintrag; installiert man danach in einen anderen Ordner, bleibt die erste Installation als Ordner stehen (Dateien nicht angefasst).
4. Installieren (in den Zielordner, Standard `%LOCALAPPDATA%\Programs\re-silver`): `re-silver.exe`, Kopie des Setups (für die Deinstallation), Verknüpfung im Startmenü (`re-silver`) und auf Wunsch auf dem Desktop, Apps-Eintrag unter `HKCU\...\Uninstall\re-silver`. Die Verknüpfung startet `re-silver.exe -shell -data "<Silver-Ordner>"`, Verknüpfung und Apps-Eintrag zeigen das Icon aus `re-silver.exe` (siehe unten).
5. Deinstallieren (Knopf im Setup oder Apps-Eintrag): Programm, Verknüpfungen, `silver.log` und Apps-Eintrag weg. `saves\` und `silver.ini` bleiben, dann bleibt auch der Ordner. Die Kopie des Setups löscht sich über ein verstecktes `cmd`, das so lange versucht, die Datei zu löschen, bis das Setup beendet ist (`setup/self_delete.*`, Test `setup_self_delete_waits_for_lock`; höchstens etwa 10 Minuten), egal wie lange die Abschlussmeldung offen bleibt.

`mods\` neben der Exe gehört dem Spieler (Mods und `load_order.txt`, `docs/modding.md`): das Setup legt dort nie etwas an und löscht nie etwas, die Deinstallation entfernt nur die oben genannten Dateien einzeln (feste Namen, kein Durchlaufen von Ordnern) und den Installationsordner selbst nur, wenn er leer ist (`RemoveDirectoryW`, `rd` ohne `/s`). Dann bleibt der Ordner samt `mods\` stehen, wie bei `saves\`. Belegt am Quelltext durch den Test `mods_setup_keeps_the_mods_folder`, der `uninstall` in `setup/setup.cpp` und `setup/self_delete.cpp` liest; das Setup selbst lief dazu nicht.

Still für Tests: `re-silver-setup.exe /S /game <ordner> [/dir <zielordner>] [/desktop] [/force]` und `/S /uninstall`. Exitcodes 0 ok, 1 Fehler, 2 unbekannte Fassung ohne `/force`, 3 keine Spieldaten. Protokoll immer in `%TEMP%\re-silver-setup.log`.

## Portable Zip (Karte 4030)

`re-silver-<version>-portable.zip` (gebaut von `tools/build_setup.py`, hängt am Release und am CI-Artefakt `re-silver-portable`) enthält einen Ordner `re-silver\` mit `re-silver.exe`, `re-silver-launcher.exe`, `LICENSE.txt`, `NOTICE.txt` und `README.txt` (Quelle `setup/portable-readme.txt`): dieselben Exes wie im Setup, keine Spieldateien. Entpacken irgendwohin, wo man schreiben darf, `re-silver-launcher.exe` starten, Silver-Ordner wählen (GOG wird gefunden), Play. Ohne Launcher: `re-silver.exe -data "<Silver-Ordner>"`. Ohne `-data` nimmt `re-silver.exe` die Spieldaten neben der Exe, sonst den in `launcher.ini` gemerkten Ordner, sonst die GOG-Installation aus der Registry (`setup/game_check.cpp`, `pick_game_dir`, Test `setup_pick_game_dir`; gilt auch für die Installation aus dem Setup). Registry, Startmenü und Apps-Eintrag bleiben unberührt, alles Geschriebene liegt im entpackten Ordner. Belegt am 15.12.2026 auf Windows 11: Zip enthält genau diese fünf Dateien, der Launcher startet aus dem entpackten Ordner ohne `launcher.ini` (Bild vom Reiter Game). Nicht geprüft: Spielstart aus dem entpackten Ordner, Steam Deck, XP (die Exes sind dieselben wie im Setup und laufen durch `tools/xp_check.py`; die Zip selbst wird dort nicht geprüft).

## Entscheidungen

- **Zielordner frei wählbar, Standard bleibt pro Benutzer (Karte 4030):** Wunsch aus einem GitHub-Issue (Launcher und Steam Deck brauchen einen festen Ordner oder ein Zip). Das Setup bleibt ohne Adminrechte, darum kein Zwang zu Program Files; wer einen geschützten Ordner wählt, bekommt die Schreibfehlermeldung. Das Zip deckt den Fall "nur entpacken" ab.
- **Pro Benutzer statt neben das Spiel:** `re-silver.exe` schreibt `silver.log`, `silver.ini` und `saves\` neben sich (`exe_directory()`, `SaveStore::default_dir()`, `default_settings_path()`). Liegt Silver unter Program Files, wäre ein Ordner daneben ohne Adminrechte nicht beschreibbar, und `silver.exe` hat ein `asInvoker`-Manifest, also keinen VirtualStore. Unter `%LOCALAPPDATA%` braucht weder Setup noch Spiel Adminrechte, und die Engine bleibt unverändert. Der Ordner des Spiels wird nur gelesen. Name im Spielordner wäre ohnehin heikel: Das Original heißt dort auch `silver.exe`.
- **Kein Inno Setup oder NSIS:** Auf dem Entwicklungsrechner ist keins installiert, das eigene Programm hat rund 500 Zeilen, baut mit `tools/build.py` und startet wie die Engine auch unter XP (Importe geprüft mit `dumpbin /imports`: nur Funktionen, die XP SP3 hat). SHA256 über CryptoAPI (`PROV_RSA_AES`, ab XP SP3); `CALG_SHA_256` blendet SDK 7.1A bei `_WIN32_WINNT=0x0501` aus und ist darum in `game_check.cpp` selbst definiert.
- **Manifest `asInvoker`:** Ohne Manifest hält Windows ein Programm mit "setup" im Namen für einen Installer und fragt per UAC nach Adminrechten.
- **Filme:** Bei den GOG-Fassungen spielen die vier AVI-Filme ohne Zutun: das Bild kommt aus den mitgelieferten `.ogv` (`docs/module-video.md`, Abschnitt "Theora der GOG-Fassung"). Ohne `.ogv` (etwa eine Disc-Fassung, ungeprüft) braucht es `tools/convert_videos.py` und ffmpeg, sonst läuft der Ton mit einem Platzhalter. Esc, Leertaste, Eingabe oder Klick überspringen den Film.
- **Eigenes Icon (5.12.2026):** `app/silver.ico`, gezeichnet von `tools/make_icon.py` (silberne Kachel mit "S" und rotem "re"-Abzeichen, bei 16 und 24 px nur "re"). Es steckt in `re-silver.exe` und im Setup, das Fenster lädt es (`engine/platform/window.cpp`), Verknüpfungen und Apps-Eintrag zeigen auf `re-silver.exe`. Vorher lieh sich die Verknüpfung das Icon aus dem `silver.exe` des Spielers, dann sah die Engine aus wie das Original. Das Icon des Originals zur Installationszeit zu holen und zu beschriften, hätte nur Verknüpfung und Apps-Eintrag erreicht, nicht Exe, Fenster und Taskleiste; eine eigene Zeichnung braucht keine Original-Assets im öffentlichen Repo. Alle fünf Größen (16, 24, 32, 48, 256 px) liegen als 32-Bit-BMP im ICO: Eine PNG-Stufe für 256 px lehnt rc.exe aus SDK 7.1A ab (`RC2176: old DIB`), die BMP-Stufe kostet rund 260 KB in Exe und Setup. Wie XP das Icon zeigt, ist nicht geprüft (XP-Testrechner derzeit nicht verfügbar).
- **Unsigniert:** Windows SmartScreen warnt beim ersten Start einer heruntergeladenen, unsignierten Exe. Die Anleitung im Release sagt, wie man fortfährt ("More info", "Run anyway").

## Neueste Fassung auf dem Entwicklungsrechner

Ist re-silver per Setup installiert (Apps-Eintrag `HKCU\...\Uninstall\re-silver`, Wert `InstallLocation`), kopiert `tools/build.py` nach bestandenem Test `silver.exe` als `re-silver.exe` und das Setup dorthin. Die Verknüpfung auf dem Desktop startet damit immer den letzten getesteten Build. Nur im Hauptarbeitsbaum auf `master`, nicht aus Agenten-Worktrees oder Zweigen und nicht mit `--no-test`. Läuft re-silver gerade, bleibt die alte Fassung und der Build warnt nur (geprüft 5.12.2026 mit gesperrter Datei, Exit 0). Der Apps-Eintrag behält seine Versionsnummer.

## Automatischer Build und Release (re-playbook Abschnitt 13)

- `.github/workflows/build.yml`: Bei jedem Push nach `master` (außer reinen Doku-Pushes) baut GitHub auf `windows-2022` mit nachinstalliertem v141_xp und SDK 7.1A Engine und Setup über `tools/build_setup.py` und hängt `re-silver-setup.exe` als Artefakt an. Ein Tag `v*` legt zusätzlich das GitHub-Release mit dem Setup an, Text aus `tools/release-notes.md`.
- `tools/build_setup.py [--version x.y.z] [--full]`: derselbe Ablauf lokal. Tests laufen im Hintergrundmodus gegen einen leeren Ordner (`.local/no-game`); Fälle mit Spieldaten (`SILVER_TEST_DATA`, 133 von 168) melden sich als übersprungen, alle anderen müssen bestehen. `--full` lässt zusätzlich alle Fälle gegen `game_dir` aus `.local/machine.json` laufen.
- `tools/release.py x.y.z [--dry-run]`: prüft den Stand (sauber, gleich `origin/master`, Tag frei), setzt das Tag und pusht es an beide Push-Adressen; den Rest macht der Workflow. Gepusht wird am Ende einer Welle.

## Der ganze Weg in einem Lauf (Karte 5699)

`uv run --no-project python -I tools/slice.py` baut das Setup (`--no-build` nimmt das aus `.local/bin`), installiert still in den leeren Ordner `.local/slice/install`, startet den installierten Launcher mit `-background -play` (Bild vom Hauptmenü), dann noch einmal mit `-set showcase=1`: der Autopilot spielt bis zum Ende des Abschnitts aus `--to` (Vorgabe `01_verdante`, Heilungen werden gezählt, dort fällt keine an), mit Spielstand im Installationsordner. Am Ende ist der Silver-Ordner unverändert (Größen und Änderungszeiten). Alles läuft unsichtbar, ohne Ton und unter einer Speichergrenze. Apps-Eintrag und Startmenü-Verknüpfung einer echten Installation werden vorher gesichert und danach zurückgespielt, die Desktop-Verknüpfung wird nicht angefasst. Protokoll und Bilder: `.local/slice/`. Braucht ein installiertes Silver (`--game` oder `game_dir` in `.local/machine.json`), läuft deshalb nicht in der CI. Gemessen am 22.12.2026 auf Windows 11 mit GOG 1.23 deutsch: mit `--no-build` rund 20 Sekunden, 10.288 Dateien im Silver-Ordner unverändert. Nicht abgedeckt: das Dialogfenster des Setups (im Hintergrundmodus gibt es keine Dialoge), die Suche nach der GOG-Installation im Dialog, XP.

## Bekannte Fassungen

| Fassung | SHA256 `silver.exe` | SHA256 `global.eng` |
|---|---|---|
| GOG 1.23 deutsch (Build 22789) | `0fa0b607...ae3d507` | `d209c975...f14e3a2` |
| GOG 1.23 English (build 22789) | `0fa0b607...ae3d507` | `265fca76...8cdf6f` |
| GOG 1.23 Russian (build 22789) | `0fa0b607...ae3d507` | `bd8ac92f...8b6168` |

Full values in `setup/game_check.cpp`. German measured on 2026-12-04, English and Russian on 2026-12-20 (GOG installers, build 22789, unpacked with innoextract). Other releases (other languages, CD) are not checked, the setup reports them as unknown.

## Tests (4.12.2026, Entwicklungsrechner, Windows 11)

- `silver_test` (`tests/test_game_check.cpp`): `setup_sha256` (SHA-256 gegen FIPS 180-2), `setup_check_missing_and_any_case` (leerer Ordner: fehlt `fixed.pal`; fremde Dateien in beliebiger Schreibweise: unbekannt), `setup_game_check` (echtes Spielverzeichnis, GOG 1.23). Volle Suite bestanden.
- Frische Kopie der GOG-Installation ohne gewandelte Filme nach `C:\Program Files (x86)\GOG Galaxy\Games\Silver re-test` (Leerzeichen und Klammern im Pfad), für den eigenen Benutzer schreibgeschützt (Deny auf WriteData, AppendData, Attribute, Delete; nicht `icacls (W)`: das verweigert auch SYNCHRONIZE, dann lässt sich keine Datei mehr lesen). Setup aus einem Download-Ordner, ohne Adminrechte und ohne vorherige Installation:
  - still installiert (Exit 0), Startmenü- und Desktop-Verknüpfung mit `-shell -data "<ordner>"`, Apps-Eintrag mit Version 0.1.0;
  - `re-silver.exe` wie über die Verknüpfung gestartet: Firmenlogo, Hauptmenü (Bildbeleg), Intro ohne Wandlung als Platzhalter mit Ton; `silver.log` und `saves\` landen im Installationsordner;
  - Fenster: Vorbelegung aus der GOG-Registry, Zustände bekannt, unbekannt (mit Hashes) und ohne Spieldaten (Installieren gesperrt);
  - Neuinstallation über eine bestehende, Deinstallation über `QuietUninstallString` mit und ohne Spielstand: Spielstand bleibt, sonst ist der Ordner weg, Verknüpfungen und Apps-Eintrag weg, Spielordner unverändert (10.284 Dateien).
- Nicht geprüft: Start auf dem XP-Testrechner (derzeit nicht verfügbar), echte Installation von Silver unter Program Files per GOG-Installer (bräuchte UAC).
