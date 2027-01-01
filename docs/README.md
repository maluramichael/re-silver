# Doku-Index

Dokumentation von re-silver, einer inoffiziellen Fan-Engine für Silver.

Eine Zeile je Datei. Suchen: `grep -rn <begriff> docs/`. Die Doku ist deutsch, `architecture.md`, `building.md`, `coop.md`, `launcher.md`, `linux.md`, `manual.md`, `modding.md`, `testing.md` und `progress.md` sind englisch. Pfade wie `docs/catalog/`, `docs/sct/` oder `docs/console/` in den Modul-Docs meinen das fremde Repo silver-sct, nicht diesen Ordner.

## Überblick und Plan

| Datei | Inhalt |
|---|---|
| [`architecture.md`](architecture.md) | Schichten, Module, Datenfluss, "wo ändere ich was", Bauen und Prüfen |
| [`xp-build.md`](xp-build.md) | Ziel, Wissensquellen, Spieldaten, Technik, Meilensteine |
| [`ghidra.md`](ghidra.md) | Ghidra-Repo der Original-Exe: benutzen, Stand, Funde aus der Einrichtung |
| [`formate.md`](formate.md) | Dateiformate: RNC, RAW und Palette, PAK, SPR, ENG, CHR |
| [`progress.md`](progress.md) | Fortschritt je Bereich (erzeugt von `tools/progress.py`, Kurve `progress.svg`) |
| `funktionen.tsv` | Alle Skriptfunktionen: Name, Argumente, Bedeutung, Stand (aus Test `function_survey`) |

## Module

| Datei | Inhalt |
|---|---|
| [`module-ablauf.md`](module-ablauf.md) | Spielablauf, Menüs, Spielstände, Einstellungen, internes Menü (F10) |
| [`ablauf/speed-modus.md`](ablauf/speed-modus.md) | Eingabefolge `-input`, Zeitquelle, Speed-Schalter und Schnappschüsse |
| [`module-anzeige.md`](module-anzeige.md) | Fenster, Vollbild, Skalierung, Ränder, Maus |
| [`module-dialoge.md`](module-dialoge.md) | Gespräche: Start aus dem Skript, Ablauf, Chronist, Rebellenlager |
| [`module-figuren.md`](module-figuren.md) | Modelle zeichnen, Rasterer, Animationen ANM und AN2 |
| [`module-funktionen.md`](module-funktionen.md) | Bedeutung der Skriptfunktionen, Wege durch das Spiel, Raumsatz in levels.sct |
| [`module-gegenstaende.md`](module-gegenstaende.md) | Rucksack, Ausrüstung, Truhen, Schlösser, Handel |
| [`module-handlung.md`](module-handlung.md) | Spielstart, Raumvarianten, Weltkarte, Filme, Spielende |
| [`module-kampf.md`](module-kampf.md) | Kampf: Angriffe, Geschosse, KI, Tod, Steuerung, Schaden |
| [`kampf/steuerung.md`](kampf/steuerung.md) | Klassisches und modernes Schema: Maus, Tasten, Ziel, Vorrang beim Klick; Eingabesystem |
| [`kampf/bosse.md`](kampf/bosse.md) | Endkämpfe, Feuerdämon, apocalypse, dragade, fangus |
| [`kampf/ki-arten.md`](kampf/ki-arten.md) | Einzelne KI-Arten: springende Gegner, Rend, Eisdrache, fplguebos, fsamnimp und weitere |
| [`kampf/gruppen-autopilot.md`](kampf/gruppen-autopilot.md) | Spezialangriffe, Munition, Laufgruppen, Gegnergeneratoren, Autopilot im Kampf |
| [`kampf/skriptfunktionen.md`](kampf/skriptfunktionen.md) | Skriptfunktionen des Kampfs: Umsetzung und Stand |
| [`kampf/bildbelege.md`](kampf/bildbelege.md) | Bilder zum Kampf und wie sie entstanden |
| [`module-magie.md`](module-magie.md) | Kugeln, Zauber, Effektskripte, Bedienung |
| [`module-navigation.md`](module-navigation.md) | Laufdaten, Türen, Ausgänge, Raumwechsel |
| [`module-oberflaeche.md`](module-oberflaeche.md) | Schriften, Mauszeiger, Hauptmenü, HUD, Inventar, Dialogfeld, Karte |
| [`module-room.md`](module-room.md) | Raumarchive: Verdeckung, Geometrie, Kamera, Farbwürfel |
| [`module-script.md`](module-script.md) | Raumskripte `.sct`: Dateiaufbau, Code, Operanden |
| [`module-spiel.md`](module-spiel.md) | Spielkern: Takt, Figuren, Befehle, Ansicht `-game` |
| [`module-spieldaten.md`](module-spieldaten.md) | Figurenwerte, Animationstabellen, Gegenstände, Zauber, Gegner, Regeln |
| [`module-szene.md`](module-szene.md) | Figuren im Raum: Projektion, Maßstab, Verdeckung, Schatten, Waffen |
| [`module-ton.md`](module-ton.md) | WAV, Mischer, DirectSound, Tontabellen, Musik und Sprache |
| [`module-video.md`](module-video.md) | Smacker, AVI, Theora der GOG-Fassung, gewandelte Filme, Raumanimationen |
| [`coop.md`](coop.md) | Co-op in the local network: rules, how it works, checks, trying it (English) |
| [`module-vm.md`](module-vm.md) | Skript-Interpreter: Werte, Variablen, Warten, Ausdrücke |
| [`vm/funktionen-figur.md`](vm/funktionen-figur.md) | Skriptfunktionen zu Figuren mit Argumenten |
| [`vm/funktionen-welt.md`](vm/funktionen-welt.md) | Skriptfunktionen zu Raum, Gegenstand, Kampf, Ton, Kamera, Dialog, Sonstiges |

## Benutzen und bauen

| Datei | Inhalt |
|---|---|
| [`manual.md`](manual.md) | Manual for players: install, launcher, controls, saves, movies (English) |
| [`testing.md`](testing.md) | What testers can play and compare, with a walkthrough video per region (English) |
| [`building.md`](building.md) | Build, checks, command line, folders (English) |
| [`installer.md`](installer.md) | Setup für Tester, automatischer Build und Release, bekannte Fassungen |
| [`launcher.md`](launcher.md) | Launcher auf anvil: Seiten, Bedienelemente, neue Einstellung, Kommandozeile (englisch) |
| [`macos.md`](macos.md) | Nativer macOS-Build mit SDL2 |
| [`linux.md`](linux.md) | Native Linux build: packages, launcher, tests, what was tried (English) |
| [`modding.md`](modding.md) | Mods: Daten ersetzen, Lua-Schnittstelle |
| `examples/room-hint/` | Beispiel-Mod |
| [`herkunft.md`](herkunft.md) | Origin of every picture in the repository, what keeps original content out (English) |

## Durchspielen

| Datei | Inhalt |
|---|---|
| [`durchspielen.md`](durchspielen.md) | Durchspiel-Lauf: Aufruf, Stand, Startwerte, Weg, Hilfen, Offen |
| [`anspielen.md`](anspielen.md) | tools/try.py (Stellen direkt anspielen), Hintergrundfenster per Taskleiste holen |
| [`loesungsweg.md`](loesungsweg.md) | Lösungsweg vom neuen Spiel bis zum Abspann in Spielreihenfolge |
| [`archiv/durchspielen-verlauf.md`](archiv/durchspielen-verlauf.md) | Verlauf: Messungen und behobene Hänger |

`images/` hält die Bilder der README.
