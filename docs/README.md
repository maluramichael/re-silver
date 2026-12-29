# Doku-Index

Eine Zeile je Datei. Suchen: `grep -rn <begriff> docs/`. Die Doku ist deutsch, `architecture.md`, `building.md`, `launcher.md`, `linux.md`, `manual.md`, `modding.md`, `testing.md` und `progress.md` sind englisch. Pfade wie `docs/catalog/`, `docs/sct/` oder `docs/console/` in den Modul-Docs meinen das fremde Repo silver-sct, nicht diesen Ordner.

## Überblick und Plan

| Datei | Inhalt |
|---|---|
| `architecture.md` | Schichten, Module, Datenfluss, "wo ändere ich was", Bauen und Prüfen |
| `xp-build.md` | Ziel, Wissensquellen, Spieldaten, Technik, Meilensteine |
| `ghidra.md` | Ghidra-Repo der Original-Exe: benutzen, Stand, Funde aus der Einrichtung |
| `formate.md` | Dateiformate: RNC, RAW und Palette, PAK, SPR, ENG, CHR |
| `progress.md` | Fortschritt je Bereich (erzeugt von `tools/progress.py`, Kurve `progress.svg`) |
| `funktionen.tsv` | Alle Skriptfunktionen: Name, Argumente, Bedeutung, Stand (aus Test `function_survey`) |

## Module

| Datei | Inhalt |
|---|---|
| `module-ablauf.md` | Spielablauf, Menüs, Spielstände, Einstellungen, internes Menü (F10) |
| `ablauf/speed-modus.md` | Eingabefolge `-input`, Zeitquelle, Speed-Schalter und Schnappschüsse |
| `module-anzeige.md` | Fenster, Vollbild, Skalierung, Ränder, Maus |
| `module-dialoge.md` | Gespräche: Start aus dem Skript, Ablauf, Chronist, Rebellenlager |
| `module-figuren.md` | Modelle zeichnen, Rasterer, Animationen ANM und AN2 |
| `module-funktionen.md` | Bedeutung der Skriptfunktionen, Wege durch das Spiel, Raumsatz in levels.sct |
| `module-gegenstaende.md` | Rucksack, Ausrüstung, Truhen, Schlösser, Handel |
| `module-handlung.md` | Spielstart, Raumvarianten, Weltkarte, Filme, Spielende |
| `module-kampf.md` | Kampf: Angriffe, Geschosse, KI, Tod, Steuerung, Schaden |
| `kampf/bosse.md` | Endkämpfe, Feuerdämon, apocalypse, dragade, fangus |
| `kampf/ki-arten.md` | Einzelne KI-Arten: springende Gegner, Rend, Eisdrache, fplguebos, fsamnimp und weitere |
| `kampf/gruppen-autopilot.md` | Spezialangriffe, Munition, Laufgruppen, Gegnergeneratoren, Autopilot im Kampf |
| `module-magie.md` | Kugeln, Zauber, Effektskripte, Bedienung |
| `module-navigation.md` | Laufdaten, Türen, Ausgänge, Raumwechsel |
| `module-oberflaeche.md` | Schriften, Mauszeiger, Hauptmenü, HUD, Inventar, Dialogfeld, Karte |
| `module-room.md` | Raumarchive: Verdeckung, Geometrie, Kamera, Farbwürfel |
| `module-script.md` | Raumskripte `.sct`: Dateiaufbau, Code, Operanden |
| `module-spiel.md` | Spielkern: Takt, Figuren, Befehle, Ansicht `-game` |
| `module-spieldaten.md` | Figurenwerte, Animationstabellen, Gegenstände, Zauber, Gegner, Regeln |
| `module-szene.md` | Figuren im Raum: Projektion, Maßstab, Verdeckung, Schatten, Waffen |
| `module-ton.md` | WAV, Mischer, DirectSound, Tontabellen, Musik und Sprache |
| `module-video.md` | Smacker, AVI, Theora der GOG-Fassung, gewandelte Filme, Raumanimationen |
| `module-vm.md` | Skript-Interpreter: Werte, Variablen, Warten, Ausdrücke |
| `vm/funktionen-figur.md` | Skriptfunktionen zu Figuren mit Argumenten |
| `vm/funktionen-welt.md` | Skriptfunktionen zu Raum, Gegenstand, Kampf, Ton, Kamera, Dialog, Sonstiges |

## Benutzen und bauen

| Datei | Inhalt |
|---|---|
| `manual.md` | Manual for players: install, launcher, controls, saves, movies (English) |
| `testing.md` | What testers can play and compare, with a walkthrough video per region (English) |
| `building.md` | Build, checks, command line, folders (English) |
| `installer.md` | Setup für Tester, automatischer Build und Release, bekannte Fassungen |
| `launcher.md` | Launcher auf anvil: Seiten, Bedienelemente, neue Einstellung, Kommandozeile (englisch) |
| `macos.md` | Nativer macOS-Build mit SDL2 |
| `linux.md` | Native Linux build: packages, launcher, tests, what was tried (English) |
| `modding.md` | Mods: Daten ersetzen, Lua-Schnittstelle |
| `examples/room-hint/` | Beispiel-Mod |

## Durchspielen

| Datei | Inhalt |
|---|---|
| `durchspielen.md` | Durchspiel-Lauf: Aufruf, Stand, Startwerte, Weg, Hilfen, Offen |
| `anspielen.md` | tools/try.py (Stellen direkt anspielen), Hintergrundfenster per Taskleiste holen |
| `loesungsweg.md` | Lösungsweg vom neuen Spiel bis zum Abspann in Spielreihenfolge |
| `archiv/durchspielen-verlauf.md` | Verlauf: Messungen und behobene Hänger |

`images/` hält die Bilder der README.
