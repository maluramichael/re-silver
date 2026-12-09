# Modul Ablauf: Spielablauf, Menüs, Spielstände, Einstellungen (Meilenstein 8)

Stand 02.12.2026, GOG-Fassung 1.23 deutsch. Der Ablauf legt sich um das Spiel (`docs/module-spiel.md`): Firmenlogo, Intro, Titel, Hauptmenü, Spiel, Spielmenü mit Speichern, Laden und Optionen, Gruppe besiegt, Abspann. Code: `engine/game/shell_flow`, `engine/game/savegame`, `engine/game/settings`, `engine/ui/game_menu`, Ansicht `app/game_shell` (Schleife) und `app/game_view` (Spiel ohne Schleife). Speed-Modus und Zeitquelle: `engine/game/input_script`, `autopilot`, `snapshots`, `game_audio`, `re/timeline.h` (anvil). Tests: `tests/test_shell.cpp` (Filter `shell`), `tests/test_savegame.cpp` (Filter `savegame`, `settings`), `test_input_script.cpp`, `test_timeline.cpp`, `test_snapshots.cpp`, `test_autopilot.cpp`.

"Belegt" heißt: steht im Test, ist an den Spieldaten geprüft oder steht im Handbuch. "Vermutet" heißt: Deutung ohne Gegenprobe am Original (das Original wurde nicht gestartet, die Exe nicht untersucht). "Offen" heißt: unbekannt, die Engine trifft eine benannte Annahme.

## Quellen

- Handbuch der GOG-Fassung (`manual.pdf`): S. 4 "Starting a game" (START beginnt ein neues Spiel, LOAD lädt), "Loading/saving in game" (Esc öffnet das Optionsmenü mit "Load"; gespeichert wird beim Chronisten, dann "Save Screen": leeren Platz anklicken, Namen eingeben, "Save"; Pfeiltasten blättern; Entf löscht), S. 5 "Setting up options" und "Sound" ("NOTE: Once set, all settings are automatically saved"), S. 16 Hinweis e (der Großvater greift ein, wenn David dem Tod nahe ist).
- `levels/global/global/global.eng`, Ereignis MENU: Texte der Menüs (mit `ui::UiStrings`, Auszug unten). Ereignis CHRONICLER mit den Themen CHRONE, CHRTWO, CHRTHREE, CHRFOUR.
- Filme unter `silver/intro/`, Bilder einmalig mit ffmpeg 7.1.1 als Prüfwerkzeug angesehen (nicht Teil der Engine, wie in `docs/module-video.md`).
- Suche nach Filmnamen in allen `.sct` (Zeichenketten): `gno/teleroom` nennt BOAT2, `levels.sct` S_BOXRLO, `outro/e_cori_1` boxrlo, `outro/e_room_2` eroom3, `outro/e_throne` spindown, `outro/e_onship` OUT2.AVI und OUTCOMP.AVI.

## Ablauf (`engine/game/shell_flow.h`)

`ShellFlow` ist eine Zustandsmaschine ohne Fenster. Die Ansicht meldet Ereignisse und führt Aufträge aus (`Request`: Film spielen, neues Spiel, Stand laden, Spiel beenden, Programm beenden). Alle Übergänge stehen im Test `shell_transitions`.

| Zustand | Inhalt | Weiter mit |
|---|---|---|
| Movie | Film läuft, Esc, Leertaste, Eingabe oder Klick überspringt den einen Film | nächster Film, danach Hauptmenü |
| MainMenu | `ui::MainMenu` auf `levels/menu.raw`: Neues Spiel, Laden, Optionen, Spiel beenden (fragt nach) | Playing, MainLoad, MainOptions, Quit |
| MainLoad, MainOptions | Laden-Seite, Optionen (Seiten des Hauptmenüs) | Esc zurück; Laden: Playing |
| Playing | Spiel läuft (`GameView`, 30 Logiktakte je Sekunde) | Esc: GameMenu; Gruppe tot: GameOver; Spielende: Credits |
| GameMenu | Spiel angehalten, Menü darüber: Weiter, Speichern, Laden, Optionen, Hauptmenü, Spiel beenden (die letzten beiden fragen SURE) | Esc oder Weiter: Playing |
| GameSave, GameLoad, GameOptions | Seiten über dem angehaltenen Spiel | Esc zurück ins Spielmenü |
| GameOver | "Game Over" (GAME_O) mit Laden, Hauptmenü, Spiel beenden | Laden, MainMenu, Quit |
| Credits | Abspann-Bildschirm (`ui::Credits`, unten); Esc, Leertaste, Eingabe oder Klick bricht ab | MainMenu |
| Quit | Programmende | |

Speichern beim Chronisten: sein Raumskript ruft 302, die Spielschleife öffnet mit `open_chronicler_save()` die Speichern-Seite und kehrt danach ins Spiel zurück (Handbuch S. 4, `docs/module-dialoge.md` "Chronist"). Zusätzlich erlaubt die Einstellung `speichern_ueberall` (Vorgabe ja) das Speichern im Spielmenü; das ist eine Abweichung vom Original.

Gruppe besiegt: `GameView::party_dead()` meldet den Tod aller Helden aus dem Kampf (`CombatSystem::party_dead`, 40 Takte nach dem Tod des letzten, damit die Todesanimation zu sehen ist; eigene Wahl), dann geht der Ablauf nach GameOver. Rückfall `party_defeated(session)`: alle Helden tot (`Actor::dead`) oder mit bekannten Werten ohne Lebenspunkte. Handbuch S. 16 Hinweis e sagt, der Großvater greife ein, wenn David dem Tod nahe ist; wie das Original den Tod der Gruppe zeigt, ist offen.

Spielende: `game_completed()` beendet das Spiel und zeigt den Abspann-Bildschirm, danach Hauptmenü. Auslöser ist `end_game` (38) in outro/e_onship nach OUTCOMP.AVI, gemeldet über `MovieSink` (`docs/module-handlung.md`). Filme aus Raumskripten (203, 204) spielt der Ablauf mit `play_game_movie` und kehrt danach ins Spiel zurück (Auftrag `GameMovieDone`).

### Abspann-Bildschirm (`engine/ui/credits.h`, `engine/assets/credits_script.h`)

Belegt an der GOG-Exe 1.23 (SHA-256 0fa0b607..., statisch gelesen; das Original wurde dabei nicht beobachtet), Test `credits_screen`:

- Weg dorthin: `end_game` (38) ist `0x49b5f0`. Es schwärzt die Paletten und merkt den Auftrag 4 in `0x6d64d4`; `0x505460` setzt daraufhin den Zustand 14, den `0x4a7f30` an `0x49acf0` gibt. Nur `end_game` setzt diesen Auftrag, und 14 schreibt nur diese Stelle in den Zustand (auch die berechneten Zustände aus Menü und Filmspieler ergeben nie 14). Aus dem Menü führt also kein Weg dorthin.
- Dazwischen läuft kein Film. `intro/outroa.smk` nennen weder die Exe noch ein Raumskript, und es zeigt dieselben Szenen wie `intro/out2.avi`, das outro/e_onship vorher spielt (Bildvergleich). Die Engine spielte es bis 07.12.2026 nach `end_game`, das war eine falsche Vermutung.
- Neun Bilder in `levels/credit` im Aufbau der `.raw` (44 Byte Kopf, Palette, Pixel, `0x49ae00`), in dieser Folge: david, jug, jennifer, draco, fuge, silver, vivienne, tarasque, silver2.
- Texte und Ablauf stehen als Programm in der Exe (Wortzahlen `0x6bb0f8`, Bildtabelle `0x6bb110`, Programm `0x6bb230`, Zeichner `0x49b340`): 88 Textzeilen, 172 Zeilen, Bildmarken 0 bis 8 und am Ende -1. Die Engine liest das zur Laufzeit aus `<spiel>/silver.exe`; im Repository steht kein Text daraus. Passen die Tabellen nicht (andere Fassung), laufen nur die Bilder, mit einer Zeile im Log.
- Schrift `font.spr`, Farben aus den ersten 32 Plätzen der Bildpalette (zwei Rampen ab 0 und 16). Mittig um x 320, in Spalten bei 80 und 390. Zeilenabstand 33 (größte Zeichenhöhe plus 12), Breite und Ausgleich vor Leerzeichen wie `0x4d02a0`.
- Der Text wandert 0,5 Pixel je Bild bei 30 Bildern je Sekunde. Ende, wenn die 172. Zeile oben hinaus ist: 11.352 Bilder, gut sechs Minuten.
- Erreicht eine Marke den Schirm (nur die oberste zählt, jede einmal), blendet das alte Bild in 128 Bildern nach Schwarz, die Schriftfarben bleiben, dann das neue in 128 Bildern ein (`0x49b0b0`, `0x4ad390`). Marke -1 blendet in 256 Bildern alles aus.
- Musik `CREDITS` aus der Musiktabelle (`0x6c6708`): volle Lautstärke, einmal (Art 3: der Stimmenplatz behält die Vorgabe von einem Durchlauf, `0x4e2310`; Art 4 setzt eine Schleife, `0x4e2070`). Die Engine spielt `sound/credits.wav` (309 s), die Musik endet also vor dem Bildschirm.
- Die Palettenstufe `0x6c806c` (0 bis 10) steht währenddessen auf 5 und wird danach zurückgesetzt.
- In Zustand 14 führt keine Eingabe aus dem Bildschirm heraus. Nach dem Ende folgt der Zustand 5 (Spiel entladen), dann das Hauptmenü.

Vermutet:

- Lage der Bilder: die Bildtabelle hat je Bild x und y, mit denen die kleinen Bilder am Rand abschließen (jug und fuge unten, fuge rechts). Die Engine nimmt diese Werte. Dagegen spricht: die GOG-Exe liest sie nicht, sondern setzt beim Bildwechsel (`0x49b570`) die Kamera auf x = (Breite - 640) / 2 und y = 0, was schmale Bilder mittig und alle oben bedeuten würde (jennifer bei 225 statt 200, jug bei y 0 statt 171). Außerdem auf dem Weg von Zustand 14 fand sich kein Aufruf, der das Bild in den Hintergrundpuffer `0x6d6214` kopiert (`0x4d7ad0` kopiert immer 640x480 und wird dort nicht gerufen). Wie und wo das Original die Bilder zeigt, ist offen und nur am laufenden Spiel zu klären.
- Die Schrift wird senkrecht auf 0 bis 479 beschnitten.
- Die Stufe 5 ist die Helligkeit in der Mitte; die Engine lässt dort ihren Helligkeitsregler weg.

Eigene Zugaben: Abbrechen mit Esc, Leertaste, Eingabe oder Klick (der Autopilot bricht sofort ab); ohne lesbare Exe die Abstände der Bilder. Nicht nachgebaut: das Ausblenden der Musik bei Marke -1 (sie ist dann schon zu Ende) und das erneute Zeigen von `silver2.smk` beim Rückweg ins Menü.

### Was vor dem Menü läuft

Belegt am Bild (ffmpeg, Bilder 20, 90, 170 bzw. Übersichten):

| Datei | Inhalt | Kopf |
|---|---|---|
| `intro/info.avi` | Infogrames-Logo, die Schleifen werden gezeichnet und eingefärbt | 640 x 480, 185 Bilder, 25/s (7,4 s) |
| `intro/intro.avi` | Geschichte: Bibliothek, Buch des Chronisten, Silvers Palast, Silver | 640 x 224, 10.908 Bilder (436 s) |
| `intro/silver2.smk` | Schriftzug "SILVER" mit Drache auf dunklem Grund | 640 x 480, 100 Bilder plus Ringbild, 25/s |
| `intro/outroa.smk` | Säulen, Sonnenuntergang, Kugel, Schiff auf See | 640 x 224, 2.039 Bilder, 24/s (85 s) |

Belegt: keines der vier nennt ein Raumskript (Suche oben), sie gehören also zur Exe. Vermutet: Reihenfolge info.avi, intro.avi, silver2.smk, Hauptmenü (übliche Folge Verlag, Intro, Titel; das Titelbild `menu.raw` zeigt denselben Schriftzug wie silver2.smk). Offen: ob das Intro bei jedem Start läuft, ob silver2.smk zwischen Intro und Menü oder anders liegt. Mit `intro=nein` in silver.ini oder `-no-intro` läuft nur der Titel.

Das Bild der AVI dekodiert die Engine noch nicht (Indeo 3, `docs/module-video.md`); der Ablauf benutzt nur `VideoView` (`app/video_view.h`) und bekommt die gewandelten Filme ohne Änderung, sobald die Ansicht sie spielt. Bis dahin zeigt der Platzhalter der Ansicht ein leeres Bild.

## Spielmenü und Seiten (`engine/ui/game_menu.h`)

Texte aus global.eng, Ereignis MENU (belegt vorhanden): CONTINUE "Weiter", SAVE "Speichern", LOAD "Laden", OPTIONS "Optionen", MAIN "Hauptmenü", QUIT "Spiel beenden", SURE "Sind Sie sicher?", YES, NO, BACK "Zurück", EMPTY "<Leer>", REPLACE "Vorhandene Datei ersetzen?", GAME_O "Game Over", dazu unbenutzt DRV_FULL "Laufwerk voll", DRV_NOT "Laufwerk nicht bereit". Dass das Original im Spielmenü genau diese Einträge zeigt, ist vermutet (CONTINUE, MAIN, SAVE, REPLACE und GAME_O gibt es sonst nirgends zu benutzen); Lage und Schrift sind eigene Wahl.

- `GameMenu`: Pause (sechs Einträge, Speichern abschaltbar) oder Game Over (drei Einträge). Esc ist "Weiter".
- `SaveLoadPage`: Liste der Plätze (13 Zeilen sichtbar, Pfeiltasten und Bild auf/ab blättern, Rollbalken), rechts das Vorschaubild 160 x 120 des gewählten Stands mit Name, Ort, Datum, Spielzeit. Speichern: ein Platz wird gewählt, der Name vorgeschlagen (Ort, etwa "Davids Haus") und getippt (Buchstaben, Ziffern, Leertaste, Rücktaste, bis 32 Zeichen), Eingabe oder "Speichern" schreibt; ein belegter Platz fragt REPLACE. Entf löscht nach Rückfrage SURE (eigene Wahl, das Handbuch nennt keine Rückfrage). Beschädigte Dateien stehen als "(beschädigt)" in der Liste.
- Optionen im Spiel: dieselben Seiten wie im Hauptmenü (`ui::MainMenu` mit `set_show_title(false)` über dem Spiel).
- Ort: Raumname aus global.eng, wenn es ihn gibt (DAVHOUSE "Davids Haus", belegt vorhanden), sonst Gebietsname (VERDANTE, GNO, ...) mit Raumordner.

## Spielstände (`engine/game/savegame.h`)

Eigenes Format; das Format des Originals ist unbekannt und wird nicht nachgebaut.

```
"RSAV", u32 Formatversion (1), u32 Zahl der Abschnitte
je Abschnitt: 4 Zeichen Kennung, u32 Länge, Inhalt
  INFO  Name, Zeitpunkt (Sekunden seit 1970), Raum, Takt
  PREV  u16 Breite, u16 Höhe, RGB je Pixel (160 x 120)
  SESS  Zustand der Session, eigene Versionsnummer (1)
  ITEM  Gegenstände: u32 Anzahl, je 5 Werte (Besitzer, Art, Anzahl, Ladung, Merker), heute leer
u32 CRC-32 (Polynom 0xEDB88320, Prüfwert "123456789" = 0xCBF43926) über alles davor
```

Unbekannte Abschnitte werden übersprungen, eine neuere Version, eine falsche Prüfsumme oder eine abgeschnittene Datei werden mit Meldung abgelehnt (Test `savegame_file_format`). Eine Datei ist etwa 75 KB groß (Zustand rund 19,6 KB, Bild 57,6 KB).

### Inhalt des Zustands (SESS)

| Teil | Felder |
|---|---|
| Session | Raum, Takt, Ausschnitt, Zwangsrollen, Eingabesystem, Zahl der Raumwechsel, Musik, Zähler der Kennungen, primärer Held, David |
| Gruppe | Kennung und Auswahl je Held |
| Figuren | alle Felder von `Actor`: Kennungen, Skriptkennung, Held/Gegner, Ruhe- und laufende Animation mit Bild, Lage, Blickrichtung, Weg mit Fortschritt, Flug, Laufen, Zustand, Ausgang, Folgen, Wegpunkte, Richtung, Lebens- und Zauberpunkte. `set` wird beim Laden über die Kennung neu aufgelöst |
| Raum | Raumanimationen (Kennung, Datei, Lage, Schleife, Starttakt, Bildzahl, Bilddauer), Wegpunkte, Raumgedächtnis, Töne in Schleife |
| Spielvariablen | alle 102 globalen, alle Objektfelder, die Raumfelder aller Räume (Raumzustände aus levels.sct und alle Änderungen der Skripte), Gebietsfelder |
| Raumskript | alle Datenwörter des laufenden Raumskripts (Datenvariablen gelten je Raumbesuch, `docs/module-vm.md`; darin halten die Skripte Merker und Figurkennungen) |
| Skriptschnittstelle | geladene Animationsnamen, Zähler für Ton- und Animationskennungen, Zustand der NullApi (Kennungen je Nummer, Zufallsgenerator, Zeitgeber) |
| Dialog, Gegenstände, Magie | ab Version 2, 3, 4 (`docs/module-dialoge.md`, `docs/module-gegenstaende.md`, `docs/module-magie.md`) |
| Raumanimationen, Zeichenreihenfolge | ab Version 14: je Animation der Takt des letzten Bildwechsels (siehe unten) |
| Kampf | ab Version 5: Kampffelder je Figur (`shield`, `shield_max`, `hold`, `dead`, `engaged`) und der Zustand des `CombatSystem` (Kämpfer mit Seite, KI, Ausrüstung, laufendem Angriff und Zeitpunkten, Zufall, Gruppe tot; `docs/module-kampf.md`, Abschnitt Spielstand). Ältere Stände: Kämpfer werden aus den Figuren neu angelegt |

Raumanimationen schreiben in das Hintergrundbild, und ihre Rechtecke überlappen sich (haven/h_oracle, palace/s_link, palace/s_room_2 und andere). Beendete Animationen standen immer im Stand, nicht aber die Reihenfolge, in der gezeichnet wurde: nach dem Laden zeichnete die Darstellung in der Reihenfolge der Liste, und das letzte Bild einer früher angelegten, später fertigen Animation verschwand unter einer anderen (Karte 3490). Jetzt merkt jede Animation den Takt ihres letzten Bildwechsels, und die Darstellung zeichnet immer in dieser Reihenfolge (`room_anims_in_draw_order`, Test `savegame_room_anim_order`). Stände bis Version 13 laden wie bisher in Listenreihenfolge.

Nicht gespeichert: Sichtfenster (Darstellung), Zähler der Skriptfunktionen, Befehlsliste (gespeichert wird zwischen zwei Takten). Speichern geht nicht, solange ein Skriptlauf angehalten ist (`can_save`; die Originalskripte halten nie an, `docs/module-vm.md`).

Laden liest erst alles, lädt den Raum und prüft die Zahl der Datenwörter (andere Spieldaten fallen so auf), erst dann wird die Session ersetzt; bei einem Fehler bleibt sie unverändert (Test `savegame_load_errors`). Danach laufen Musik und die Raumgeräusche in Schleife mit ihren alten Kennungen wieder an. Skript 0 läuft beim Laden nicht.

Belegt (Test `savegame_exact`): vier Läufe (neues Spiel in davhouse mit Stand bei Takt 100; gno/boilarea vor und nach einem Raumwechsel, mit Sekune in der Gruppe; verdante/burntedg bei Takt 0) werden mitten im Lauf gespeichert, in eine Session geladen, die vorher in einem anderen Raum lief, und mit denselben Befehlen weitergespielt. Ergebnis: gleicher `state_hash` und Byte für Byte derselbe gespeicherte Zustand wie ohne Unterbrechung, auch über Raumwechsel nach dem Laden. Gegenprobe: ohne Wiederherstellen der Datenwörter und der NullApi schlagen 10 der Prüfungen fehl. Dazu `shell_save_load_cycle`: Neues Spiel, 80 Takte, Speichern über das Spielmenü, weiterspielen, Hauptmenü, Laden: Zustand wie beim Speichern.

### Plätze und Ablage

- 20 Plätze, `save01.sav` bis `save20.sav`. Das Handbuch nennt keine Zahl, aber "To scroll through the saved game slots, use the up and down cursor keys": es gibt mehr Plätze, als die Liste zeigt (13 sichtbar). Die Zahl ist eigene Wahl (offen).
- Ordner `<exe>/saves` (Option `-saves`). Begründung: XP hat für Spiele keinen eigenen Benutzerordner, das Spiel läuft aus seinem Ordner, `silver.ini` liegt daneben, der Ordner ist leicht zu sichern. Auf neueren Windows-Fassungen in einem schreibgeschützten Ordner (Programme) schlägt das Schreiben mit Meldung fehl; dann `-saves` setzen.
- Geschrieben wird erst eine Zwischendatei, dann ersetzt (ein Abbruch beim Schreiben zerstört den alten Stand nicht).

## Einstellungen (`engine/game/settings.h`, `<exe>/silver.ini`)

Handbuch S. 5: alle Einstellungen werden automatisch gespeichert; die Engine schreibt silver.ini bei jeder Änderung im Optionsmenü. Eigene einfache Datei, Schlüssel in ASCII:

| Schlüssel | Wert | Herkunft |
|---|---|---|
| `helligkeit` | 0 bis 100, 50 unverändert | Handbuch S. 5 (BRIGHT); Umsetzung als Gamma 2 bis 0,5 vor der Ausgabe, eigene Wahl |
| `menue_auto_schliessen` | ja/nein | MENU_SET (Kreismenü, noch ohne Wirkung) |
| `energieanzeige_immer` | ja/nein | ENERGY: Immer/Kampf, wirkt auf die Leiste |
| `waffenwechsel_automatisch` | ja/nein | AUTO_RAN (noch ohne Wirkung) |
| `dialog` | text, sprache, beides | DIALOGUE; `Settings::subtitles()` und `speech()` für den Dialog-Baustein |
| `linkshaender_maus` | ja/nein | LFTMOUSE: tauscht die Maustasten; die andere Tastenbelegung (Handbuch S. 14, Spalte "Left Hand Keys") ist offen |
| `lautstaerke_effekte`, `_musik`, `_sprache` | 0 bis 100 | SFX_VOL, MUS_VOL, SPEC_VOL; an die Kategorien des Mischers, quadratisch (eigene Wahl), 0 ist aus |
| `intro` | ja/nein | eigene: Logo und Intro beim Start |
| `speichern_ueberall` | ja/nein | eigene: Speichern im Spielmenü statt nur beim Chronisten |
| `steuerung` | klassisch, modern | wirkt im Spiel (`GameView::set_modern_controls`): klassisch `ClassicInput` mit Strg-Gesten und Magie per Strg plus Klick, modern `ModernInput` (W/A/S/D, Aktionstasten, `docs/module-kampf.md`) und Magie auf 1 bis 8, Q, E; `-controls classic|modern` überschreibt; noch nicht im Optionsmenü |
| `menuetaste` | Name: F4, F9 bis F12, Insert, Home, End, Pause; Vorgabe `F10` (F1 bis F3 und F5 bis F8 gehören im klassischen Schema dem Spiel, belegt in `engine/game/magic_input.cpp` und `combat_input.cpp`) | Taste des internen Menüs (unten), `game/key_names.h`; einstellbar im Menü selbst und im Launcher |
| `entwicklerreiter` | ja/nein, Vorgabe nein | Reiter Dev im internen Menü, nur mit Haken im Launcher und nie im Original-Modus (`Settings::menu_developer`) |
| `fenster_faktor`, `vollbild`, `aufloesung` (z. B. 1920x1080), `seitenverhaeltnis` (4:3, 16:9, 16:10), `filter` (pixel, glatt, kanten) | | vorbereitet für Meilenstein 9; heute wirkt nur `fenster_faktor` |

Eine Schwierigkeitsstufe gibt es im Original nicht (belegt: weder Handbuch S. 5 noch die Menütexte in global.eng nennen eine). Unbekannte Schlüssel und unlesbare Werte werden übergangen und ins Log geschrieben, Werte auf ihren Bereich geklemmt (Test `settings_ini`).

## Eine Schleife (`app/game_shell.cpp`)

```
silver.exe -data <spiel> [-shell] [-skipintro|-playintro] [-saves <ordner>] [-ini <datei>] [-mute] [-scale n] [-controls classic|modern]
silver.exe -data <spiel> -game [gebiet/raum] [-state n] [-arrive n] [-hero hsekune ...] [-enemy name:x,z] [-item n] [-orbs all]
silver.exe ... -shell -input "wait,2;click,320,353;wait,4;key,esc;click,320,174;type, Anfang;key,return;shot,a.bmp;quit"
```

Spielablauf und `-game` laufen durch dieselbe Schleife und dasselbe `GameView` (bis 06.12.2026 hatte `-game` eine eigene Schleife und eine eigene `-input`-Sprache). `-game` unterscheidet sich nur darin: sofort im Spiel ohne Menüs, `silver.ini` wird nicht gelesen, Esc beendet, der Tod der Gruppe führt nicht nach Game Over, nach dem Abspann endet das Programm. Probe beim Umbau: bei gleichen Takten liefern alter und neuer Build bytegleiche Bilder (boilarea, davhouse, Kreismenü).

- Startfilme (Karte 3431): Firmenlogo `intro/info.avi` und Intro `intro/intro.avi` werden standardmäßig übersprungen (silver.ini `[ablauf]` `skipintro=ja`, Vorgabe). `skipintro=nein` oder `-playintro` lässt sie wie im Original laufen, `-skipintro` (alt: `-no-intro`) überspringt sie trotz ini; `-playintro` schlägt `-skipintro`, beide schlagen die Datei (`skip_startup_movies`, Test `settings_ini`). Esc, Leertaste, Eingabe oder Klick beendet jeden laufenden Film, auch Titelfilm und Abspann. Der alte Schlüssel `intro=` wird ignoriert. Das Optionsmenü bleibt wie im Original (nur die Seiten aus dem Handbuch S. 5), eine Zeile dafür gibt es nicht.
- `-controls` überschreibt `steuerung` aus silver.ini; `-combat-bot` lässt den Autopiloten des Kampfs David spielen (Bildbelege, `docs/module-kampf.md`). Mit `-no-intro` läuft der Titelfilm noch: der erste Klick überspringt ihn, erst der zweite trifft das Hauptmenü (`wait,1;click,320,353;wait,1;click,320,353` startet ein neues Spiel).
- Log (`silver.log`): jeder Zustandswechsel mit Takt, Filme, Speichern und Laden mit Raum und Takt, am Ende Zähler der Skriptfunktionen.

## Internes Menü (F10, `engine/game/internal_menu.h`)

Alle re-Nachbauten haben ein gleich aufgebautes Menü für die Einstellungen im laufenden Spiel (re-playbook Abschnitt 37, Gerüst `re/menu.h` aus anvil: Reiter, Zeilen als Tabelle, Navigation, Werte). Esc bleibt das Spielmenü des Originals, daran ändert das Menü nichts. Die Menütaste ist F10 und einstellbar (silver.ini `menuetaste`, Zeile "Menu key" im Reiter Controls des Menüs, Auswahl im Reiter Controls des Launchers). Sie öffnet und schließt das Menü im Spiel und in den Menüs und Filmen des Ablaufs; auf Seiten wie Laden und Speichern wirkt sie auch, denn jede Taste der Auswahl ist dort unbelegt.

| Teil | Datei | Aufgabe |
|---|---|---|
| Tabelle | `engine/game/settings_menu.*` | eine Tabelle: Reiter, Zeilen, ini-Abschnitt und Schlüssel, Vorgaben, Bereiche, englische Beschriftungen; Abbildung `Settings` und Zeilen in beide Richtungen; zeichnet nichts |
| Bedienung | `engine/game/internal_menu.*` | Tasten, Menütaste, Bindung, Aktionen, `internal_menu_allowed`; hält ein `re::menu::Menu` |
| Zeichnen | `engine/ui/menu_canvas.*` | `re::menu::Canvas` auf einem `Surface`: halbdurchsichtige Flächen und die Spielschrift `font.spr` mit denselben Paletten wie das Spielmenü (Grau normal, Braun gewählt) |
| Maus | `engine/game/menu_hits.*` | Trefferflächen von Reitern und Zeilen, abgeleitet aus einem Mitschnitt von `Menu::draw` (siehe Maus unten) |
| Fenster zu Eingabe | `engine/game/window_input.*` | Maus und Tasten des Fensters als `InputFrame` samt Flanken; eine Stelle für die Schleife und für den Fenstertest |
| Menütaste | `engine/game/key_names.*` | Namen der wählbaren Tasten, Vorgabe F10 |
| Einbau | `app/game_shell.cpp` | je Takt `InternalMenu::update`, Anwenden der Änderungen, Aktionen |

**Reiter und Zeilen** (nur Einstellungen aus `Settings`, Beschriftungen englisch):

| Reiter | Zeilen |
|---|---|
| Game | Energy bars always, Auto weapon change, Pie menu closes, Dialogue (Text, Speech, Text and speech), Left hand mouse, Control scheme (Classic, Modern), Save anywhere |
| Graphics | Brightness (Fünferschritte), Fullscreen, Whole-number scaling, Blurred borders |
| Sound | Effects, Music, Speech (0 bis 100 in Zehnerschritten) |
| Controls | Menu key |
| Saves | Load game, Save game |
| Dev | Combat bot, Autopilot (siehe unten) |

**Verhalten.** Solange das Menü offen ist, gehört ihm die Eingabe: `GameView::update` läuft nicht (kein Takt der Session, nichts geht ans Spiel), `ShellFlow` bekommt nichts (Esc schließt nur das Menü), Film und Abspann stehen (die Filmzeit wird um die Dauer des Menüs verschoben), die Tonlogik hält an wie beim Spielmenü, die Maus wird nicht eingefangen. Die Zeitbasis (`re::Timeline`) läuft weiter, also auch die Eingabefolge. Beim Schließen geht es nahtlos weiter. Das Log nennt Öffnen und Schließen mit Takt und Spieltakt (`Internes Menü geöffnet (Takt n, Spieltakt s)`), der Spieltakt steht dazwischen. Tastatur: Pfeile wählen und ändern, Enter und Leertaste lösen aus, Q und E oder Tab und Umschalt+Tab wechseln den Reiter, Esc schließt. Auf der Zeile "Menu key" bindet Enter die nächste Taste aus der Liste (Esc bricht ab, andere Tasten werden ignoriert).

**Maus** (Karte 3824, `InternalMenu::set_assets`, `engine/game/menu_hits.*`). `re::menu::Menu` kennt die Zeilengeometrie nur in `draw`; `measure_menu` malt dasselbe `Menu::draw` in einen Mitschnitt (erste Fläche ist das Fenster, die ersten Texte sind die Reiter, danach je Zeile Beschriftung und Wert) und leitet daraus Reiter- und Zeilenrechtecke ab, mit den Schriftmaßen von `ui::make_measure_canvas`. Ändert das Gerüst die Maße, folgen die Flächen von selbst, solange die Reihenfolge der Zeichenaufrufe bleibt. Bedienung: Zeile anklicken wählt sie und löst aus wie Enter (Schalter und Auswahl schalten weiter, "Load game"/"Save game" laufen, die Tastenzeile wartet auf eine Taste); bei Zahlenzeilen ändert ein Klick links der Fenstermitte um einen Schritt zurück, rechts davon vor (eigene Wahl, kein Schieber). Reiter anklicken wechselt den Reiter (die Zeile beginnt oben). Die Maus über einer Zeile wählt sie, sobald sie sich bewegt (nicht schon beim Öffnen und nicht, solange sie ruht, damit die Tastatur weiterkommt). Rechtsklick und Linksklick außerhalb des Fensters sind "zurück" wie Esc (beim Tastenfang: abbrechen, auch ein Linksklick). Schließt ein Klick das Menü, bekommen Spiel und Seiten weder den Druck noch das Loslassen dieses Klicks (`consumed` bleibt bis zum Loslassen). Der Zeiger des Spiels (`ui::MouseCursor`) bleibt über dem Menü sichtbar, die Maus ist solange nicht auf das Fenster eingesperrt. Ohne `set_assets` bedient nur die Tastatur. Kein Mausrad: das Fenster meldet es nicht.

Änderungen gelten sofort und stehen sofort in silver.ini (`apply_settings` in `app/game_shell.cpp`, dieselbe Wirkung wie beim Optionsmenü des Originals: Helligkeitstabelle, Lautstärken, Energieanzeige, Steuerschema; dazu Speichern-Erlaubnis, Fenster und Vollbild, Skalierung und Ränder). Im Hintergrundmodus und mit `-ini` gelten dieselben Regeln wie dort (`persist_settings`). Beim Öffnen kommen die Zeilen aus `Settings`, spätere Änderungen von außen (Alt+Enter, Optionsseite des Originals) gelten also im nächsten Öffnen.

**Nie offen** im Hintergrundmodus, mit `-autopilot`, `-combat-bot`, `-input` und `-headless` (`MenuRun`, `internal_menu_allowed`; re-playbook Abschnitte 18 und 30: ein bedientes Menü zählt dort als Hilfe). **Ausnahme nur für Tests:** die Umgebungsvariable `SILVER_MENU_TEST=1` (`internal_menu_test_switch`, `MenuRun::test_switch`) lässt das Menü im Hintergrundmodus zu, damit sich F10 im unsichtbaren Fenster prüfen lässt; Autopilot, Kampfbot, Eingabefolge und kopflos bleiben gesperrt, auch mit ihr. Eine Umgebungsvariable und kein Startschalter, also kein Feld im Launcher (`docs/launcher.md`); `tools/menu-smoke.py` und die Tests `menu_window_*` setzen sie. Läufe ohne Tastendruck der Menütaste ändert es nicht: bei geschlossenem Menü reicht `update` die Eingabe unverändert durch. Belegt an einem `-input`-Lauf der ganzen Schleife (`key,f10` tut nichts, Esc öffnet weiter das Spielmenü des Originals) und am Durchspiel-Test, der unverändert im Takt 353926 endet (er läuft über den Routenfahrer, nicht über `run_game`, belegt also nur die Spiellogik).

**Original-Modus** (`originalmodus=ja`): das Menü ist erreichbar, zeigt aber nur die Einstellungen, keinen Entwicklerreiter. Der Reiter Dev (kurz, damit alle Reiter in das Fenster passen) erscheint nur, wenn im Launcher auf dem Reiter Developer "Developer tabs in the in-game menu" gesetzt ist (`entwicklerreiter=ja`) und der Original-Modus aus ist. Seine Zeilen gelten nur für den laufenden Lauf und stehen nicht in silver.ini; es sind genau die zwei Funktionen, die die Engine schon hat: `GameView::set_combat_bot` und `GameView::set_autopilot`. Der Autopilot des Menüs wirkt im `GameView` (Dialoge, Fragen, Gefährtenwahl, Händler, Weltkarte); Filme und Abspann überspringt weiter nur `-autopilot` auf der Kommandozeile. Cheats (Unverwundbarkeit, Heilen, Raumsprung) gibt es in der Engine nicht, deshalb auch keine Zeilen dafür.

**Saves.** "Load game" und "Save game" öffnen die vorhandenen Seiten (`ui::SaveLoadPage`) über den `ShellFlow`: aus dem Spiel wie Esc zum Spielmenü, von dort die Seite; Zurück führt ins Spielmenü. Laden geht im Spiel, im Spielmenü, im Hauptmenü und nach dem Tod der Gruppe; Speichern nur im Spiel und im Spielmenü, mit `Settings::save_allowed` und `can_save`. Wo es nicht geht, zeigt die Zeile "(not here)" und tut nichts. Bei `-game` fehlen beide (dort gibt es kein Spielmenü).

**Fenster.** F10 ist für Windows eine Systemtaste: ohne Gegenmaßnahme öffnete das Loslassen das Systemmenü und fing Pfeile und Enter ab. `Window::handle_message` schluckt F10 bei Drücken und Loslassen (`engine/platform/window.cpp`). Belegt am Haken `WH_CALLWNDPROC` des Fenstertests: ohne die Behandlung schickt `DefWindowProc` nach F10 ein `WM_SYSCOMMAND` mit `SC_KEYMENU` (Kontrollfenster), mit ihr nie; die Probe an der Quelle (Behandlung herausgenommen) macht `menu_window_no_system_menu` rot. Alt+Leertaste öffnet das Systemmenü weiter wie bei jedem Fenster (nicht angefasst).

**Belegt:** Tabelle gegen `Settings` und silver.ini (Test `menu_settings_roundtrip`: jeder Wert jeder Zeile über Menü, Settings, Datei und zurück, Vorgaben gleich), Original-Modus ohne Entwicklerzeilen (`menu_original_mode`), nie offen (`menu_not_allowed`, mit und ohne Test-Schalter), Menütaste und ini (`menu_key_ini`), Bedienung, Bindung, Aktionen und Entwicklerzeilen (`menu_input_*`), Zeichnen und Layout aller Reiter in einem 640 x 480 großen Bild (`menu_draw`).
- Maus (`menu_mouse_*`, nur `InputFrame`): Trefferflächen gleich den Aufrufen von `Menu::draw` mit dem echten Zeichenstift in allen sechs Reitern (`menu_mouse_geometry`) und gegen Pixel (`menu_mouse_pixels`: beim Wechsel der Auswahl ändern sich genau die Pixel der beiden Zeilen); Klick auf Zeile n wählt n und löst aus, Zahlenzeilen links und rechts der Mitte, Reiter, Aktionen, Tastenfang, Rechtsklick, Klick außerhalb, Zurückhalten bis zum Loslassen, Hover (`menu_mouse_click_rows`, `menu_mouse_tabs_actions_keys`, `menu_mouse_back_and_hover`).
- Fenster (`menu_window_*`, minimiertes Fenster ohne Fokus im Hintergrundmodus, Tasten und Maus als `PostMessage`): F10 als `WM_SYSKEYDOWN`/`WM_SYSKEYUP` öffnet, Pfeile, Enter, Esc bedienen es, das Spiel sieht davon nichts (`menu_window_f10_keys`); ohne Test-Schalter öffnet es nicht, mit Autopilot oder Eingabefolge auch mit ihm nicht (`menu_window_background_gate`); kein `SC_KEYMENU`, keine Menüleiste, die Pfeile gehen ans Spielmenü, mit Gegenprobe (`menu_window_no_system_menu`); eine `GameSession` bleibt offen auf Takt und Zustand stehen und läuft danach in den Zustand einer Sitzung ohne Menü (`menu_window_pause_resume`); das Menürechteck unterscheidet sich im offenen Bild vollständig vom Bild ohne Menü (141120 von 141120 Pixeln), nach Esc ist das Bild wieder genau das davor (`menu_window_image`); Reiter, Zeilen, Zurück per Fensternachricht (`menu_window_mouse`). Die Schleife (`GameView`, `ShellFlow`) steckt in silver.exe und ist im Testprogramm nicht gelinkt: dort ersetzt eine `GameSession` mit derselben Bedingung (`game && !menu_on`) die Ansicht.
- Echter Lauf (`tools/menu-smoke.py`, `silver.exe -shell -scale 1 -skipintro -mute -shot ... -quit ...` mit `SILVER_MENU_TEST=1`, Fensternachrichten von außen an das Fenster nach PID): drei Läufe, F10 öffnet und schließt zweimal, der Spieltakt steht (61 bis 61 und 114 bis 114) und läuft dazwischen weiter, im offenen Bild unterscheidet sich das Menürechteck zu 100 % vom Bild ohne Menü (`docs/images/internal-menu-window.png`), nach dem Schließen zu 1,5 % (Weltanimation). Der Zeiger des Spiels ist über dem Menü zu sehen.

**Nicht belegt:** das Verhalten von F10 und der Maus im Fenster auf XP (nur Windows 11 geprüft, die Fensternachrichten sind dieselben); Hover und Klicks mit echter Maus (die Tests schicken Nachrichten, keine Hardwareeingabe); Mausrad.

## Mods (`engine/mods/`, `docs/modding.md`, Karte 3773)

Mods ändern Dateien und Logik, ohne dass der Spielordner angefasst wird. Beschreibung für Mod-Autoren und die Lua-Schnittstelle: `docs/modding.md` (englisch, mit Versionen).

- **Laden** (`run_game`, nach den Einstellungen): `ModSet::load(<exe>/mods, LoadMode)`. `LoadMode::Original` (Einstellung `originalmodus`) lädt nichts, weder Dateien noch Lua. Ohne `mods/load_order.txt`, ohne aktive Zeile oder ohne Ordner läuft das Spiel ohne Mods (belegt: `mods_default_is_no_mods`). Die Entscheidung gilt für diesen Start, ein Umschalten im internen Menü wirkt erst beim nächsten.
- **Dateien**: `GameData::set_overlay` bekommt die Tabelle "Pfad relativ zum Spielordner, klein, mit `/`" auf die Datei im Mod-Ordner; `GameData::path` und `root_path` (`fixed.pal`, `options.pal`) schlagen dort zuerst nach. Ohne Overlay bleibt alles bit-gleich (`mods_overlay_priority`). Ein Mod ersetzt eine Datei oder liefert eine neue; Verzeichnislisten (`find`, `list_rooms`) kommen nur aus dem Spielordner. Konflikte (zwei aktive Mods, dieselbe Datei) meldet `silver.log` und der Launcher; die oberste Zeile gewinnt (`mods_conflicts`).
- **Lua**: `GameView::use_mods` legt `SessionMods` an, wenn ein aktiver Mod ein `script` hat. Je Takt in `GameView::update`: Tasten (`on_key`, nur die freien Tasten ohne die Menütaste) vor dem ersten Takt, nach jedem `GameSession::tick` die Ereignisse (`on_room_enter` über `room_changes`, Kampfereignisse des Takts, `on_tick`). Lua läuft nie mitten im Takt und nie aus Kampf oder Skript heraus; Änderungen gehen über `apply_heal`, `apply_damage`, `ItemSystem::give` und `GameVars`. Texte (`ui.text`) gelten bis zum nächsten Takt und werden in `GameView::draw` über der Szene mit der Spielschrift gezeichnet.
- **Zufall und Takt**: jeder Mod hat eine eigene Folge (`engine.random`, aus `GameSession::seed()` und der Mod-Nummer), die Folge der Ereignisse hängt nur vom Spielablauf ab, nie von der Uhr oder dem Bildtakt. Belegt: ein Mod, der nur liest, ändert den Zustand nach 300 Takten nicht (`mods_session_idle_mod_keeps_the_game_identical`, `state_hash`).
- **Nicht gespeichert**: Lua-Zustand steht nicht im Spielstand; nach Laden oder neuem Spiel beginnt jeder Mod neu mit `on_game_start`.
- **Zuschauen und Aufnahmen**: `-showcase` läuft ohne Mods (die Takte sind die des Durchspiel-Tests) und nennt die aktiven im Log; Läufe mit `-input` und alle anderen Läufe über `run_game` schreiben die Liste (`Mods: ...`) in `silver.log`.
- **Setup**: `mods\` bleibt bei der Deinstallation stehen (`docs/installer.md`).
- **Launcher**: Reiter Mods (`launcher/mods_tab.cpp`, `docs/launcher.md`), schreibt `load_order.txt`.
- Offen: Lua-Mods auf Windows XP nicht geprüft (kein Testgerät mit XP verfügbar), `ui.text` kennt nur die Schrift `font` in der Standardfarbe, Mods können keine Dateien in `GameData`-Listen ergänzen (`find`).

## Eingabefolge (`engine/game/input_script.h`)

`-input "folge"` oder `-input @datei`. Befehle sind durch `;` oder Zeilenende getrennt, Werte durch `,`; Zeilen, die mit `#` beginnen, sind Kommentare. Koordinaten in 640 x 480. Zeitbasis sind Logiktakte zu 1/30 s ab Programmstart; der Zähler läuft auch, während die Spiellogik steht (Menü, Film, Weltkarte). In Klammern die Dauer, der folgende Befehl wirkt erst danach.

| Befehl | Takte | Wirkung |
|---|---|---|
| `wait,s` / `ticks,n` | s x 30 / n | warten |
| `click,x,y`, `rclick,x,y`, `ctrlclick,x,y` | 2 | drücken, im nächsten Takt loslassen |
| `dclick,x,y` | 4 | zwei Klicks im Abstand von 2 Takten |
| `move,x,y`, `down,x,y`, `drag,x,y`, `up`, `rdown,x,y`, `rup` | 1 | Maus, Kampfgesten |
| `key,<taste>`, `type,text` | 1 | Taste (`esc return space tab quote back del up down pgup pgdn f1..f12` oder Zeichen), Text tippen |
| `hold,<taste>`, `release,<taste>`, `ctrl,1\|0`, `shift,1\|0` | 0 | Tasten halten, wirkt mit dem nächsten Befehl |
| `goto,gebiet/raum[,zustand]`, `var,wort,wert`, `map`, `orb,kugel[,stufe]`, `exit,n\|gebiet[/raum]`, `walk,x,y,z`, `clickzone,art` | 1 | Werkzeuge (`docs/module-handlung.md`) |
| `shot,datei.bmp`, `snapshot,datei.sav` | 1 | Bild, Schnappschuss |
| `die`, `end`, `chronicler` | 1 | Gruppe besiegt, Spielende, Speichern beim Chronisten |
| `quit` | 1 | Ende |

Der Spielablauf zählte bis 06.12.2026 in Bildern zu 1/20 s. `wait,s` bleibt in Sekunden, ergibt dort jetzt aber 30 statt 20 Logiktakte; ältere Befehlszeilen im Spielablauf mit langen Wartezeiten treffen also andere Spielstellen (`docs/module-kampf.md`, Bildbelege).

Auch ältere `-game -input`-Zeilen verschieben sich: `shot` dauert jetzt 1 Takt (vorher 0), `click`, `rclick` und `ctrlclick` 2 (vorher 1, ohne eigenes Loslassen), `dclick` 4 (vorher 3), `var` und `map` 1 (vorher 0). Beim Umbau fiel das an einer Probe auf: `shot,a.bmp;rclick,320,240` nahm vorher das schon offene Kreismenü auf, jetzt den Raum davor; bei gleichen Takten waren die Bilder alt und neu bytegleich. Die Aufrufe bei den Bildbelegen in `module-kampf.md`, `module-magie.md` und `module-gegenstaende.md` sind auf dem Stand von damals und treffen heute leicht andere Takte.

## Zeitquelle (`re/timeline.h`, Karte 3469)

Die Schleife zählt Logiktakte in `re::Timeline` (30 Hz, höchstens 10 Takte nachholen). Die Uhr bestimmt nur, wie viele Takte fällig sind. Aus dem Zähler leiten sich ab: `InputFrame::ui.time` (HUD- und Kreismenü-Animationen, Doppelklick, Haltezeiten der Kampfgesten), die Filmzeit, die Eingabefolge, `-shot-tick`, `-quit-tick`. Raumanimationen, Dialogzeilen, Magie und Figuren rechneten schon vorher in Takten der Session. Auch der animierte Mauszeiger (`ui::MouseCursor`) nimmt sein Bild allein aus dieser Zeit; bis 07.12.2026 zählte er ab dem Bild, in dem er zuerst gezeichnet wurde, also je nach Tempo verschieden (Test `timeline_mouse_cursor`; zu sehen war es nicht, die Bilder der Animation sind 1x1).

Befund am Code vor dem Umbau (06.12.2026): Filme liefen nach der Uhr (`-game` auch mit `-input`), HUD-Animationen im freien Spiel nach der Uhr, Sprache und Geräusche spielten im Menü weiter, während die Logik stand, und das Raumarchiv der Darstellung hing davon ab, wie oft gezeichnet wurde.

- **Sprünge** laufen über eine Stelle (`Timeline::jump`): neues Spiel, Laden, Raumwechsel (auch durch `goto`), Ende oder Überspringen eines Films. Angesammelte Zeit verfällt.
- **Ton** (`game/game_audio.h`): er wird von der Logik angestoßen und hat keine eigene Uhr. Steht die Logik (Spielmenü, Weltkarte), halten Effekte und Sprache an (`Mixer::set_hold`), die Musik läuft weiter (eigene Wahl). Ab `-speed 2` ist er stumm.
- **Darstellung:** `GameView::update` bringt Raumarchiv und Raumanimationen nach jedem Takt auf Stand, auch wenn nicht gezeichnet wird.
- **Filme** enden nach Bildzahl durch Bildrate (`VideoView::duration`), dekodiert wird erst beim Zeichnen. Im Spiel haben Filme keinen Ton (`start_audio` ruft nur der Betrachter `-video`).

Belegt ohne Tongerät mit einem Doppel, das je Stimme die Position meldet (`tests/test_timeline.cpp`): Sprache an der Stelle der Zeile, im Menü angehalten, nach dem Überspringen die neue Zeile; nach Laden und Raumwechsel nur Musik und Schleifen des Raums von vorn; im Zeitraffer keine Stimme und danach nichts aufgestaut.

## Speed-Modus (re-playbook Abschnitt 29)

| Schalter | Wirkung |
|---|---|
| `-speed n` | n Logikschritte je Bild, Eingaben und Aufnahmen in der inneren Schleife |
| `-headless` | kein Warten, kein Ton, gezeichnet nur an Aufnahme-Takten; braucht ein Ende (`-quit-tick`, `-quit` oder `quit`) |
| `-shot-tick n` (mit `-shot datei.bmp`), `-quit-tick n` | Bild und Ende nach Logiktakt n (wie `ticks,n;shot` in der Eingabefolge) |
| `-game gebiet/raum -state n` | Sprung |
| `-load datei.sav` | direkt in einen Spielstand oder Schnappschuss |
| `-snapshot datei.sav [-snapshot-tick n]` | Stand nach Takt n, ohne `-snapshot-tick` am Ende |
| `-snapshot-dir ordner` | ein Stand je Raumwechsel (`<nummer>-<gebiet>_<raum>.sav`) |
| `-autopilot` | Filme, Dialoge, Fragen (Ja), Gefährtenwahl (alle), Händler und Weltkarte durchklicken; keine Rätsel, kein Laufen |

Am Ende steht `x s Spielzeit in y s (n Takte)` im Log. Sobald eine Eingabefolge, `-speed`, `-headless`, `-shot-tick`, `-quit-tick` oder `-snapshot-tick` gesetzt ist, läuft die Schleife in festen Schritten (ein Logiktakt je Schritt). Ein normaler Start läuft nicht in festen Schritten: die Uhr bestimmt die Zahl der Takte (geändert hat sich dort nur, was unter Zeitquelle steht).

**Schnappschüsse** sind gewöhnliche Spielstände (Format unten), ohne Vorschaubild. Geschrieben wird nur, wo das Spiel speichern kann: mitten in einem Dialog, Film oder Auftritt wartet die Anforderung auf den ersten möglichen Takt. Nicht im Stand und darum nach dem Laden neu: der Taktzähler des Laufs (Eingabefolge und `-shot-tick` zählen ab 0), offene Fenster, Mausposition (für denselben Bildvergleich nach dem Laden `move,x,y` mitgeben), Gestenzustand und Zähler der Autopiloten.

**Bytegleich:** `pwsh -File tools/probe-speed.ps1` lässt drei Fälle (Raum mit Magie und Gegner, neues Spiel mit Autopiloten, Spielablauf mit Film und Menü) normal, mit `-speed 8` und mit `-headless` laufen und vergleicht die Bilder. Gemessen am 06.12.2026 auf dem Entwicklungsrechner: 120 s Spielzeit (neues Spiel) normal in 120 s, mit `-speed 8` in 15 s, kopflos in 3 s.

Offen: ein Lauf durch die ganze Handlung bis zum Abspann (Karte 3297, der Autopilot ist die Grundlage); Aufnahme eigener Eingaben als Eingabedatei.

## Schnittstelle zu anderen Bausteinen

| Für | Was |
|---|---|
| Dialoge | `Settings::subtitles()`, `speech()`; Speichern beim Chronisten über `Story::take_save_request()`. Im Ablauf läuft das Spiel über `GameView` (unten), der Dialog ist dort eingehängt |
| Spieldaten, Kampf | neue Felder in `Actor` oder der Session in `SaveAccess::save/load` (`engine/game/savegame.cpp`) ergänzen und `kSessionStateVersion` erhöhen (Kampf: Version 5); Game Over über `GameView::party_dead` |
| Gegenstände | `SaveGame::items` (Abschnitt ITEM) ist vorbereitet |
| Video | Ablauf benutzt nur `VideoView(data, datei, false, false)`, `update(t)`, `finished()`, `draw()` |
| Spielende | `ShellFlow::game_completed()` aus dem Skript des letzten Raums |

Kleine Änderungen an vorhandenen Dateien: `GameSession` und `GameApiImpl` nennen `SaveAccess` als friend; `GameSession::loop_sounds_` merkt Töne in Schleife (gesetzt in `play_loaded_sound`, gelöscht in `stop_playing_sound` und beim Raumwechsel); `GameVars` gibt seine Tabellen heraus (`object_fields`, `scene_fields`, `level_fields`, `replace_fields`); `NullApi::state()/set_state()`; `MainMenu::set_show_title`; `app/game_view.h` hält `GameView` (Spiel ohne eigene Schleife, auch für `-game`).

## Bildbelege

Im Bilderordner der Karte (BMP und PNG), Entwicklungsrechner, 640 x 480, ein Lauf mit `-input`:

| Datei | Inhalt |
|---|---|
| `ablauf-film-info-avi`, `ablauf-film-intro-avi` | Firmenlogo und Intro als AVI: noch leerer Platzhalter der Filmansicht (Indeo 3) |
| `ablauf-titel` | Titel `silver2.smk` |
| `ablauf-hauptmenue` | Hauptmenü |
| `ablauf-spiel-neu` | neues Spiel nach 4 s in davhouse |
| `ablauf-spielmenue` | Esc im Spiel: Spielmenü über dem abgedunkelten Spiel |
| `ablauf-speichern-eingabe` | Speichern-Seite, Name "Davids Haus Anfang" getippt |
| `ablauf-speichern-liste` | zwei Stände, Vorschaubild, Ort, Datum, Spielzeit |
| `ablauf-optionen-sound`, `ablauf-optionen-einstellungen` | Optionen im Spiel |
| `ablauf-laden` | Laden aus dem Hauptmenü (Titelbild dahinter) |
| `ablauf-vor-speichern`, `ablauf-geladen` | Spiel direkt vor dem Speichern (Takt 221) und nach dem Laden desselben Stands aus dem Hauptmenü: David an derselben Stelle der Treppe |
| `ablauf-gruppe-besiegt` | Game Over (ausgelöst mit `die`) |
| `ablauf-abspann`, `ablauf-nach-abspann` | Stand 02.12.2026: Film `outroa.smk` nach `end`, danach Hauptmenü (seit 07.12.2026 der Abspann-Bildschirm) |

## Belegt, vermutet, offen

Belegt: Spielstände stellen den Zustand exakt wieder her (gleiche Befehle danach, gleicher Zustand, auch über Raumwechsel); Format mit Prüfsumme und Version; Fehler beim Laden lassen die Session unverändert; Menütexte in global.eng; Handbuch: Esc öffnet das Menü mit Laden, Speichern beim Chronisten, Entf löscht, Einstellungen werden automatisch gespeichert, keine Schwierigkeitsstufe; Inhalt der Filme am Bild; info, intro, silver2 und outroa nennt kein Skript.

Vermutet: Reihenfolge der Startfilme; Einträge des Spielmenüs; Gruppe besiegt als Menü mit Laden.

Offen: Zahl der Plätze im Original; Format und Ort der Originalstände; wie das Original den Tod der Gruppe zeigt; wo es die Bilder des Abspanns hinlegt; ob das Intro jedes Mal läuft; Tastenbelegung der Linkshändermaus; ob `speichern_ueberall` ab Werk aus sein soll (wie das Original); Musik im Hauptmenü (keine gefunden, die Engine spielt keine).

## Nächste Schritte

1. Standardstart: `silver.exe` ohne Optionen startet `-shell`.
2. Entscheiden, ob `speichern_ueberall` ab Werk auf nein steht (Speichern nur beim Chronisten wie im Original).
3. Kampf: Tod der Gruppe aus echten Lebenspunkten; Spielende aus `levels/outro/`.
4. Gegenstände in den Abschnitt ITEM; Werte aus engine/gamedata in den Zustand.
5. Optionen für Steuerschema und Auflösung, sobald Meilenstein 9 sie nutzt.
