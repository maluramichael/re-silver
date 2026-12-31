# XP-Build: eigene Engine für Silver

Ziel: für Silver (Spiral House / Infogrames, 1999) eine eigenständige Engine in C++ für Windows XP, die die Original-Spieldaten liest. Kein Code aus `silver.exe`, keine Hooks, keine Original-DLLs. Das alte Ziel dieses Repos ("open source silver engine", Vorbild KeeperFX für Dungeon Keeper) wird damit eingelöst. Aufbau und Arbeitsweise wie bei der Gruntz-Engine desselben Autors.

## Ziel

`silver.exe` startet auf dem XP-Testrechner (XP SP3) aus dem Spielverzeichnis oder mit `-data <pfad>`, zeigt Titel und Menü, lädt einen Raum mit Hintergrund, Figuren und Skript und lässt David durch die Räume laufen, kämpfen und reden. Anspruch: klare Module mit festen Grenzen, RAII, Fehler als Ausnahmen mit lesbarer Meldung, jede Formatannahme mit Herkunft im Kommentar, belegt und vermutet getrennt (`docs/formate.md`).

## Wissensquellen

Nur gelesen, nichts kopiert, nichts aus den Klonen ausgeführt.

| Quelle | Stand | Lizenz | Wofür |
|---|---|---|---|
| silvie von Lucas Petitiot (Asset-Extraktor in C), github.com/othias/silvie | `8f1c7eb` | GPL-3.0 | Feldfolgen von RAW, PAK, SPR, ENG, CHR; Schlüssel der ENG-Verknüpfung. Wegen GPL nur Formatwissen übernommen, Code eigenständig |
| dernc von Jon Skeet (in silvie enthalten) | | | Ablauf von RNC ProPack Methode 1, eigenständig nachgebaut (`core/rnc.cpp`) |
| silver-reversing-sct von nadavshemesh, github.com/nadavshemesh/silver-reversing-sct | `b4a1a8d` | keine angegeben | SCT-Skriptformat (`docs/sct/*.md`), Kataloge für Gegenstände, Gegner, Figuren, Räume, Töne, Spielvariablen und Skriptfunktionen. Enthält Exes, die nicht ausgeführt werden |
| Eigene Funde dieses Repos (2018) | `classes/silver.CT`, `classes/silver.reclass`, `patches/window_mode` | Apache-2.0 | Lage von Spielerwerten im Speicher der Original-Exe (Lebenspunkte, Mana), Fenstermodus über einen d3d9-Proxy. Für die Engine nur als Hinweis auf Spielwerte |
| Vortrag "Game Reverse Engineering 101" des Autors, github.com/maluramichael/silver-reverse-engineering-presentation | `6dd5da8` | Apache-2.0 | Hintergrund: Lebenspunkte als 4-Byte-Ganzzahl, Gegnerliste neben dem markierten Gegner. Keine Formatbeschreibungen |
| Jarrah (Rekompilierung der Steam-Exe in C) | nicht mehr abrufbar (Dezember 2026) | | wäre nur Hintergrund gewesen, da aus der Original-Exe abgeleitet |

Die GOG-Exe selbst ist eine SDL2/OpenGL-Portierung und wird nicht untersucht.

## Spieldaten

GOG-Fassung 1.23 deutsch (Build 22789), installiert (Pfad in `.local/machine.json` als `game_dir`, Vorlage `tools/machine.example.json`). Bestand und Formate: `docs/formate.md`. Nichts davon gehört ins Repo, `.gitignore` sperrt die Endungen.

## Technik

- C++17, CMake, Visual Studio 2022 mit Toolset v141_xp, Win32, statische Runtime, Windows SDK 7.1A, Mindestversion 5.01. Bauen: `uv run --no-project python -I tools/build.py` (baut und testet gegen `game_dir`).
- Grafik: Software-Renderer in 32 Bit (`gfx/surface`, `gfx/rasterizer`), Ausgabe per GDI `StretchDIBits`. Begründung: die Räume sind vorgerenderte 8-Bit-Hintergründe mit eigener Palette, das läuft auf jedem XP ohne Geräteverlust. Für die Figuren reicht der eigene Rasterer (wenige hundert Flächen je Figur), Direct3D 9 ist nicht nötig.
- Ton: eigener Mischer über DirectSound (`dsound.dll`, auf XP SP3 vorhanden), IMA-ADPCM selbst dekodiert.
- Filme: eigener Smacker-Dekoder; für die 4 AVI (Indeo 3.2) nimmt die Engine seit dem 22.12.2026 die Theora-Dateien, die GOG daneben legt (libtheora), sonst die einmalig mit ffmpeg gewandelte Fassung (`docs/module-video.md`).
- Entpacken: eigenes RNC ProPack Methode 1 (`core/rnc`), mit beiden Prüfsummen.
- Keine API ab Vista, keine neueren CRT-DLLs. Prüfen mit `dumpbin /imports`.

### Aufbau

Abhängigkeiten nur von oben nach unten: `app` → `game` → `scene`, `world`, `script`, `ui`, `audio`, `video` → `gfx`, `assets` → `core`. `assets` kennt kein Windows-Grafik-API (nur Dateisuche), `gfx` liest keine Dateien, die Spiellogik braucht kein Fenster.

| Ort | Inhalt |
|---|---|
| `engine/core/` | `bytes.h` (ByteView, ByteReader aus anvil `re/bytes.h`), `file.h` (dünner Kopf auf anvil `re/file.h`, Pfade UTF-8), `rnc` (RNC ProPack), `log` |
| `engine/assets/` | `game_data` (Spielverzeichnis, Dateisuche, Raumliste), `image` (Palette, RAW), `room_pak` (PAK), `room_data` (Verdeckung, Geometrie, Kamera, Farbwürfel; `docs/module-room.md`), `sprite_sheet` (SPR), `dialogue` (ENG), `model` (CHR), `animation` (ANM/AN2; `docs/module-figuren.md`), `script` (SCT; `docs/module-script.md`) |
| `engine/gfx/` | `surface` (Bildspeicher, 8-Bit-Bild mit Palette zeichnen, BMP speichern), `rasterizer` (Dreiecke mit Z-Puffer und Textur), `math3d.h`, `model_draw` (Skelettlage, CHR zeichnen) |
| `engine/platform/` | `window` (Win32-Fenster, Tasten, Maus, Ausgabe per GDI) |
| `engine/world/` | Laufdaten, NavMesh mit Wegsuche, Mausklick auf den Boden, Ausgänge, Zonen- und Raumtabelle, Ankunftspunkte (`docs/module-navigation.md`) |
| `engine/scene/` | `room_scene`: Figuren mit der Raumkamera in den Raum, Verdeckung, Schatten, Waffen an Knoten (`docs/module-szene.md`) |
| `engine/script/` | Skript-VM, GameApi mit allen 313 Funktionen, Funktionstabelle, Spielvariablen, NullApi (`docs/module-vm.md`) |
| `engine/audio/` | WAV (IMA-ADPCM), Mischer, DirectSound, Tontabelle aus `sfxdefs.sct`, Musik (`docs/module-ton.md`) |
| `engine/video/` | Smacker-Dekoder, Raumanimationen, AVI-Leser (`docs/module-video.md`) |
| `engine/ui/` | Schriften, Widgets, Mauszeiger, Hauptmenü, Leiste, Kreismenü, Inventar, Dialogfenster, Weltkarte (`docs/module-oberflaeche.md`) |
| `engine/game/` | Spielkern ohne Fenster: `GameSession`, Figuren, Gruppe, Befehle (`Command`), Eingabeschemata, GameApi-Umsetzung, Dialoge (`dialog_runner`), Spielstände (`savegame`), Einstellungen (`settings`), Ablauf (`shell_flow`) (`docs/module-spiel.md`, `docs/module-dialoge.md`, `docs/module-ablauf.md`) |
| `engine/gamedata/` | Spieldaten und Regeln: Figuren, Animationen je Aktion, Gegenstände, Zauber, Gegner aus den Datenskripten (`game_database.h`), Regeln (`rules.h`); `docs/module-spieldaten.md`, Ansicht `-gamedata` |
| `app/` | silver.exe: `-data`, `-room gebiet/raum` (Bild auf/ab blättert, Pfeile scrollen, `-overlay` zeigt Geometrie und Verdeckung, Tab schaltet weiter, `-scroll x,y`), `-model chars/x/x.chr [-anim datei] [-model-yaw grad]` (`app/model_view`), `-raw datei`, `-sprite datei`, `-scale n`, `-quit s` (unbeaufsichtigt, ohne Fehlerdialog), `-shot datei.bmp`, `-shot-at s` |
| `tests/` | silver_test.exe `<spielverzeichnis> [filter]`: alle Leser gegen alle Dateien, dazu je Modul ein `test_*.cpp` |

## Meilensteine

Jeder Meilenstein endet mit einem Lauf auf dem Entwicklungsrechner (`-shot`) und, sobald er wieder da ist, auf dem XP-Testrechner, mit Bildern im Bilderordner (`screenshots` in `.local/machine.json`).

| Nr | Inhalt | Fertig, wenn | Stand |
|---|---|---|---|
| 1 | Archive und Bilder: RNC, PAK, RAW, Paletten, SPR, ENG, CHR lesen, Testrahmen gegen alle Dateien | alle 308 PAK, 50 SPR, 119 ENG, 388 CHR lesbar | erledigt 02.12.2026 (nur Entwicklungsrechner) |
| 2 | Räume zeichnen: Hintergrund mit Scrollen, Abschnitte 3 bis 6 der PAK deuten (Verdeckung, Geometrie, Kamera), Raumskript SCT lesen (Ausgänge, Startpunkte) | ein Raum steht im Fenster, scrollt, Ausgänge führen in den nächsten Raum | erledigt bis auf den Spielablauf: Scrollen, Raumdaten, Laufnetz mit Wegsuche, Ausgänge (Flächen mit Flag 3) mit Ziel und Ankunft, Raumwechsel in der Ansicht `-nav` |
| 3 | Figuren und Animationen: CHR mit Textur zeichnen (Kamera aus dem PAK), ANM abspielen, David und Bewohner an ihren Plätzen, Verdeckung durch den Hintergrund | David steht animiert im Raum | erledigt: Figuren texturiert mit Skelett und Animation im Raum, Raumkamera, Verdeckung, Schatten, Schwert an der Hand (`-actor`) |
| 4 | Steuerung und Kampf: Laufen per Maus auf der Raumgeometrie, Gruppe, Angriff, Treffer, Lebenspunkte, Gegner-KI aus den Skripten | ein Kampf in einem frühen Raum lässt sich spielen | erreicht (`docs/module-kampf.md`): Kampf mit Dialogen, Gegenständen, Magie und Spielstand zusammengeführt; Übungskampf in verdante/davhouse mit echten Dialogen bis zum Skriptende, auch im Spielablauf (`-shell`); Strg-Gesten, Gegner-KI, Gefährten, modernes Schema aus den Einstellungen; ein Weg für Schaden, Heilung und Tod (Hieb, Pfeil, Zauber), Ausrüstung aus dem Rucksack, Kampfzustand im Spielstand (Version 5), Tod der Gruppe führt zu Game Over; offen: Gegnergeneratoren, KI-Tabellen der Gegner, Spezialangriffe, Lauf auf dem XP-Testrechner |
| 5 | Menü und Oberfläche: Titelbild, Hauptmenü, Inventar und Zauber aus den SPR, Schriften, Dialoge aus den ENG mit Antworten | vom Titel ins Spiel, Dialog mit einem Bewohner | erreicht: `-shell` führt vom Logo über Intro und Hauptmenü ins Spiel, Dialoge mit Bewohnern samt Sprache, Ja/Nein und Gefährtenwahl (`docs/module-ablauf.md`, `docs/module-dialoge.md`); Bausteine (Menü, Leiste, Kreismenü, Inventar, Dialoge, Karte, alle Schriften); Anbindung an das Spiel offen |
| 6 | Ton: WAV über DirectSound, Sprachausgabe zu den Dialogen, Musik | Schritte, Stimmen, Musik | Baustein fertig (alle 3.231 WAV, Musik, Tontabelle, Sprachdateien zu Antworten); Anbindung an das Spiel offen |
| 7 | Zwischensequenzen: eigener Smacker-Decoder für die SMK (Intro, Raumanimationen) | Intro läuft, animierte Raumteile bewegen sich | Smacker fertig (alle 362, Raumanimationen an Skriptlage); AVI-Wandlung läuft (dritte Runde) |
| 8 | Ganzes Spiel: Ablauf vom Intro über Menü und alle Gebiete bis zum Abspann, Speichern und Laden, Gefährten, Händler | das Spiel lässt sich von Anfang bis Ende durchspielen | Ablauf mit Menü, Spielmenü, 20 Speicherplätzen und Einstellungen fertig (`docs/module-ablauf.md`); Handlung (`docs/module-handlung.md`): Vorspiel, Skript-Raumwechsel, Raumvarianten, Klickflächen, Karte mit Reise, Filme aus Skripten, Spielende mit Abspann; vom Vorspiel sind 264 von 266 Räumen aus levels.sct erreichbar, je Gebiet ein Übergang im Test; offen: Befehlslisten (277) und Kampfausgänge im Endspiel |
| 9 | Moderne Steuerung, Breitbild, 4K (02.12.2026) | WASD und Aktionstasten statt Klicken und Mausschwingen; Spiel in 16:9 bis 3840x2160 mit scharfen Figuren | offen |
| 10 | Koop-Mehrspieler (02.12.2026: "Kirsche auf der Sahne, ganz am Ende", erst nach allen anderen) | zwei bis drei Spieler spielen die Geschichte gemeinsam im LAN | gebaut 29.12.2026 (`docs/coop.md`), geprüft mit zwei Programmen auf einem Windows-Rechner; offen: zwei Rechner, Mac, XP |

### Meilenstein 9: Moderne Steuerung, Breitbild, 4K (Planskizze)

Moderne Steuerung (wählbar im Optionsmenü, klassisch bleibt Vorgabe wie im Original):
- Laufen mit WASD relativ zur Raumkamera (Bildschirm oben = in die Tiefe des Bildes, Richtung aus der Kamera aus PAK-Abschnitt 5 abgeleitet), Umschalt rennt. Bewegung als Richtungsbefehl mit Gleiten an den Rändern des NavMesh, keine Wegsuche. Ausgänge löst das Hineinlaufen in die Ausgangsfläche aus.
- Aktionstasten statt Klick und Mausschwung: Schlag, Schwung links, Schwung rechts, Ausfall, Rückhand, Spezialangriff, Ausweichen, Schild halten, Fernkampf, Zauber auf Kugel 1 bis 8. Ziel automatisch: nächster Gegner im Blickkegel, Wechsel mit einer Taste. Kreismenü und Inventar auf Tasten, Pause.
- Belegung frei änderbar (Optionsmenü, gespeichert). Spielpad optional: über die winmm-Joystick-Schnittstelle (auf XP vorhanden), XInput nur, wenn die DLL zur Laufzeit gefunden wird.
- Technik: Eingabeschemata setzen Tasten in dieselben `Command`-Objekte um, die Logik kennt nur Befehle (passt zur Koop-Vorarbeit).

Breitbild und 4K:
- Ausgabeauflösung frei (Fenster und Vollbild, z. B. 1920x1080, 2560x1440, 3840x2160), Seitenverhältnis 4:3 oder 16:9/16:10.
- Breitbild: Räume mit größerem Hintergrund als 640x480 (129 von 308 PAK, `docs/formate.md`) zeigen mehr vom Raum statt zu scrollen; schmalere Räume stehen mittig mit Rand (wählbar: Rand, leicht gezoomt). Die Hintergründe sind fest vorgerendert, mehr Bild als im PAK gibt es nicht.
- Scharfe Figuren: 3D-Figuren werden in Ausgabeauflösung gerastert (Kamera skaliert), nur der Hintergrund und die Verdeckungsmasken werden hochskaliert. Filter für den Hintergrund wählbar (Pixel, glatt, eigener Kantenfilter); keine fremden Filter mit unpassender Lizenz.
- Oberfläche an den Bildrändern verankert und ganzzahlig skaliert (Sprites 2x, 3x), Schriften ebenso.
- Ausgabe: GDI reicht bis etwa 1080p; für 4K wahlweise Direct3D 9 (auf XP vorhanden) zum Hochskalieren und Anzeigen, GDI als Rückfall. Umgesetzt (`renderer=d3d9`, `docs/module-anzeige.md`): Direct3D 9 zeigt nur an und skaliert auf der Grafikkarte, gerechnet wird weiter in Software; Vorgabe bleibt GDI. Auf XP-Hardware ist 4K kaum zu erwarten, dieselbe Exe läuft aber auch auf aktuellen Windows-Rechnern.
- Vorarbeit ab jetzt: Logik und Szene ohne feste 640x480, Sichtfenster und Ausgabeauflösung als Parameter.

### Meilenstein 10: Koop (Planskizze)

Umgesetzt, Regeln und Technik: `docs/coop.md`. Abweichung vom Plan: ein Mitspieler bringt eine eigene Figur mit, statt einen Gefährten zu übernehmen.

- Idee: Silver führt bis zu drei Helden gleichzeitig (Handbuch: Auswahl mit 1 bis 3). Jeder Mitspieler steuert einen Helden der Gruppe, der Gastgeber den Rest; ohne Mitspieler bleibt alles wie im Einzelspiel.
- Gastgeber führt allein Spiellogik, Skript-VM, Gegner-KI und Zufall; Mitspieler schicken nur Eingaben (Ziele, Angriffe, Kreismenü-Aktionen) und bekommen Zustandsänderungen (Lagen, Animationen, Treffer, Inventar, Raumwechsel). Das verträgt Unterschiede in Bildrate und Rechenleistung besser als Gleichschritt (Lockstep) und passt dazu, dass die Raumskripte Spielvariablen global ändern.
- Netz: Winsock 2 über TCP (auf XP vorhanden, keine weitere DLL), Suche im LAN per UDP-Rundruf, feste Taktrate der Spiellogik (Voraussetzung: Logik und Darstellung sind bis dahin getrennt, `engine/game` ohne Fenster).
- Regeln für Dialoge, Zwischensequenzen und Raumwechsel: alle Spieler sehen sie gemeinsam, der Gastgeber blättert; Raumwechsel nur, wenn die Gruppe zusammen ist (wie im Original, wo Helden folgen).
- Spielstände gehören dem Gastgeber, Mitspieler bringen keinen eigenen Stand mit.
- Vorarbeit, die schon jetzt gilt: Spiellogik deterministisch und ohne Fenster halten, Eingaben als Befehlsobjekte (`Command`) statt direkter Maus-/Tastenabfragen in der Logik.

## Parallele Arbeit

Seit 02.12.2026 arbeiten mehrere Agenten in eigenen Git-Worktrees (`.claude/worktrees/`, gitignored) an getrennten Modulen; `engine/CMakeLists.txt` sammelt die Quellen per Glob, deshalb braucht niemand eine gemeinsame Dateiliste. Ein Integrationsschritt führt die Zweige zusammen, baut, testet und zeichnet die Bilder. Jeder Zweig bringt seine Tests mit (`tests/test_<modul>.cpp`).

Erste Runde (02.12.2026): drei Zweige parallel (Raumskripte, Raumdaten, Figuren), danach zusammengeführt; Konflikte gab es nur in `app/main.cpp` und `app/CMakeLists.txt`. Neue Ansichten deshalb weiter als eigene Datei unter `app/` anlegen und in `main.cpp` nur einhängen.
