# Windows-Installer

`re-silver-setup.exe` installiert Engine und Launcher für den angemeldeten Benutzer. Die Beschreibung für Silver steht in `setup/setup.cpp`. Fenster, Kommandozeile, Installation und Deinstallation kommen aus [anvil::setup](https://github.com/maluramichael/anvil/blob/v0.55.1/docs/setup.md). `setup/CMakeLists.txt` packt Engine, Launcher, `LICENSE` und `NOTICE` über `anvil_add_setup` ein. Spieldaten liefert der Spieler.

## Was das Setup tut

1. Der Dialog schlägt den Silver-Ordner aus dem letzten Apps-Eintrag (`SilverDir`) oder aus der GOG-Registry vor. `setup/game_check.cpp` sucht `fixed.pal`, `silver\levels\menu.raw` und `silver\levels\global\global.eng`. Danach vergleicht es die SHA-256-Werte von `silver.exe` und `global.eng` über `re::sha256_file`. Fehlen Spieldaten, bleibt Installieren gesperrt. Bei einer unbekannten Fassung zeigt das Fenster die Hashes an und fragt vor dem Installieren nach.
2. Der Zielordner ist vorausgewählt aus `InstallLocation` des letzten Apps-Eintrags oder aus `%LOCALAPPDATA%\Programs\re-silver`. Anvil verlangt einen absoluten Pfad ohne relative Bestandteile und lehnt den Silver-Ordner selbst ab. Das Setup braucht keine Adminrechte (`asInvoker` im Anvil-Manifest). Im Zielordner müssen später auch die Programme schreiben können.
3. Das Setup installiert `re-silver.exe`, `re-silver-launcher.exe`, `LICENSE.txt`, `NOTICE.txt` und eine Kopie von `re-silver-setup.exe`. Es legt `launcher.ini` mit dem gewählten Silver-Ordner an, wenn die Datei im Ziel fehlt. Die Verknüpfungen im Startmenü (`re-silver\re-silver`) und auf Wunsch auf dem Desktop öffnen den Launcher ohne Argumente. Beide zeigen wie der Apps-Eintrag das Icon der Engine.
4. Über den Setup-Dialog oder den Apps-Eintrag deinstallieren. Anvil entfernt die fünf ausgelieferten Dateien, die Verknüpfungen, den Apps-Eintrag und das in der Spec genannte `silver.log`. Die laufende Setup-Kopie wird nach ihrem Ende gelöscht. Spielstände, `silver.ini`, `launcher.ini` und `mods\` bleiben im Ordner. Den Installationsordner entfernt Anvil, wenn er leer ist.

Die eigene Zeichnung in `app/silver.ico` steckt auch im Setup. `tools/make_icon.py` schreibt alle Stufen als 32-Bit-BMP, da der Ressourcen-Compiler des Windows SDK 7.1A die PNG-Stufe abgelehnt hat. Windows SmartScreen kann beim ersten Start der unsignierten Datei warnen.

## Stille Installation und Tests

| Schalter | Wirkung |
|---|---|
| `/S` | Ohne Fenster und Rückfragen. |
| `/game <Ordner>` | Installierte Kopie von Silver. |
| `/dir <Ordner>` | Ziel für re-silver. Ohne Angabe gilt der zuletzt registrierte Ordner oder der Standardordner. |
| `/force` | Eine unbekannte Fassung installieren. |
| `/desktop` | Zusätzlich eine Desktop-Verknüpfung anlegen. |
| `/uninstall` | Die registrierte Installation entfernen. |
| `/testroot <Ordner>` | Eigene Testinstallation, Verknüpfungen und isolierter Apps-Eintrag. Der Test-Zielordner muss unterhalb von `/testroot` liegen. |
| `-shot <Datei.png> -quit` | Den Setup-Dialog außerhalb der Bildschirme aufnehmen und anschließend schließen. |

Die Exitcodes von Anvil sind 0 für Erfolg, 1 für Fehler, 2 für eine unbekannte Fassung ohne `/force` und 3 für fehlende Spieldaten. Das Protokoll liegt in `%TEMP%\re-silver-setup.log`. Programmstarts für Tests laufen über `tools/hidden.py`.

```powershell
uv run --no-project python -I tools/hidden.py --timeout 60 .local/bin/re-silver-setup.exe /S /game "<Silver-Ordner>" /dir "E:\Setup-Test\install" /testroot "E:\Setup-Test"
uv run --no-project python -I tools/hidden.py --timeout 60 .local/bin/re-silver-setup.exe /S /uninstall /testroot "E:\Setup-Test"
```

## Portable Zip (Karte 4030)

`re-silver-<version>-portable.zip` (gebaut von `tools/build_setup.py`, hängt am Release und am CI-Artefakt `re-silver-portable`) enthält einen Ordner `re-silver\` mit `re-silver.exe`, `re-silver-launcher.exe`, `LICENSE.txt`, `NOTICE.txt` und `README.txt` (Quelle `setup/portable-readme.txt`): dieselben Exes wie im Setup, keine Spieldateien. Entpacken irgendwohin, wo man schreiben darf, `re-silver-launcher.exe` starten, Silver-Ordner wählen (GOG wird gefunden), Play. Ohne Launcher: `re-silver.exe -data "<Silver-Ordner>"`. Ohne `-data` nimmt `re-silver.exe` die Spieldaten neben der Exe, sonst den in `launcher.ini` gemerkten Ordner, sonst die GOG-Installation aus der Registry (`setup/game_check.cpp`, `pick_game_dir`, Test `setup_pick_game_dir`; gilt auch für die Installation aus dem Setup). Registry, Startmenü und Apps-Eintrag bleiben unberührt, alles Geschriebene liegt im entpackten Ordner. Belegt am 15.12.2026 auf Windows 11: Zip enthält genau diese fünf Dateien, der Launcher startet aus dem entpackten Ordner ohne `launcher.ini` (Bild vom Reiter Game). Nicht geprüft: Spielstart aus dem entpackten Ordner, Steam Deck, XP (die Exes sind dieselben wie im Setup und laufen durch `tools/xp_check.py`; die Zip selbst wird dort nicht geprüft).

## Neueste Fassung auf dem Entwicklungsrechner

Ist re-silver per Setup installiert (Apps-Eintrag `HKCU\...\Uninstall\re-silver`, Wert `InstallLocation`), kopiert `tools/build.py` nach bestandenem Test `silver.exe` als `re-silver.exe`, den Launcher und das Setup dorthin. Die Verknüpfung auf dem Desktop startet damit immer den letzten getesteten Build. Nur im Hauptarbeitsbaum auf `master`, nicht aus Agenten-Worktrees oder Zweigen und nicht mit `--no-test`. Läuft re-silver gerade, bleibt die alte Fassung und der Build warnt nur (geprüft 5.12.2026 mit gesperrter Datei, Exit 0). Der Apps-Eintrag behält seine Versionsnummer.

## Automatischer Build und Release (re-playbook Abschnitt 13)

- `.github/workflows/build.yml`: Bei jedem Push nach `master` (außer reinen Doku-Pushes) baut GitHub auf `windows-2022` mit nachinstalliertem v141_xp und SDK 7.1A Engine und Setup über `tools/build_setup.py` und hängt `re-silver-setup.exe` als Artefakt an. Ein Tag `v*` legt zusätzlich das GitHub-Release mit dem Setup an, Text aus `tools/release-notes.md`.
- `tools/build_setup.py [--version x.y.z] [--full]`: derselbe Ablauf lokal. Tests laufen im Hintergrundmodus gegen einen leeren Ordner (`.local/no-game`); Fälle mit Spieldaten (`SILVER_TEST_DATA`) melden sich als übersprungen, alle anderen müssen bestehen. `--full` lässt zusätzlich alle Fälle gegen `game_dir` aus `.local/machine.json` laufen.
- `tools/release.py [--dry-run]`: setzt das Tag `v<Version>` aus `project(silver VERSION x.y.z)` in `CMakeLists.txt` auf den gepushten `origin/master`, vorher die Version dort und `## New since <letzte Version>` in `tools/release-notes.md` anheben. Es verlangt einen sauberen Stand, ein freies Tag, einen grünen Build auf GitHub und dessen Artefakte `re-silver-setup`, `re-silver-portable`, `re-silver-linux` (Beleg: `tools/release.py`); den Rest macht der Workflow. Gepusht wird am Ende einer Welle.

## Der ganze Weg in einem Lauf (Karte 5699)

`uv run --no-project python -I tools/slice.py` baut das Setup oder verwendet es mit `--no-build` aus `.local/bin`. Das Skript installiert mit `/testroot` in `.local/slice/install` und prüft Programme und Startmenü-Verknüpfung. Es startet den installierten Launcher mit `-background -play`, fotografiert das Hauptmenü und spielt den Abschnitt aus `--to` (Vorgabe `01_verdante`). Nach der Deinstallation vergleicht der Test die gespeicherte Launcher-Konfiguration, den Spielstand und eine Datei in `mods\` byteweise. Er vergleicht Größe und Änderungszeit der Dateien im Silver-Ordner. Protokoll und Bilder liegen in `.local/slice/`. Der Test braucht Windows und die Spieldaten aus `--game` oder `.local/machine.json`.

`silver_test` prüft die Spielordner-Erkennung mit `setup_check_missing_and_any_case` und `setup_game_check`, Windows zusätzlich mit `setup_pick_game_dir` und `setup_launcher_game_roundtrip`. `tools/xp_check.py` prüft die Importe und PE-Header der Windows-Builds statisch.

## Bekannte Fassungen

| Fassung | SHA256 `silver.exe` | SHA256 `global.eng` |
|---|---|---|
| GOG 1.23 deutsch (Build 22789) | `0fa0b607...ae3d507` | `d209c975...f14e3a2` |
| GOG 1.23 English (build 22789) | `0fa0b607...ae3d507` | `265fca76...8cdf6f` |
| GOG 1.23 Russian (build 22789) | `0fa0b607...ae3d507` | `bd8ac92f...8b6168` |

Full values in `setup/game_check.cpp`. German measured on 2026-12-04, English and Russian on 2026-12-20 (GOG installers, build 22789, unpacked with innoextract). Other releases (other languages, CD) are not checked, the setup reports them as unknown.
