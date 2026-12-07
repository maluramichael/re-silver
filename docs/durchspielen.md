# Durchspiel-Lauf

Ein Test spielt das Spiel vom neuen Spiel an in Spielreihenfolge durch, nur mit Handlungen, die auch ein Spieler hat: laufen, Ausgang benutzen, ansprechen, Klickfläche, Gegenstand benutzen und ausrüsten, kämpfen, Dialog beantworten. Kein `debug_goto`, keine gesetzten Skriptvariablen. Karte #3297, Stand 07.12.2026.

## Aufruf

```
SILVER_BACKGROUND=1 .local/bin/silver_test.exe "C:/GOG Games/Silver" playthrough
```

- Test `tests/test_playthrough.cpp`, Route je Abschnitt in `tests/playthrough/NN_name.route` (wird zur Laufzeit gelesen, Änderungen an der Route brauchen keinen Neubau).
- Nach jedem Abschnitt liegt ein Spielstand in `.local/playthrough/NN_name.sav`, der Test lädt ihn gleich wieder. Das Protokoll der Engine steht in `.local/playthrough/playthrough.log`.
- `SILVER_PLAY_FROM=<abschnitt>` beginnt beim Spielstand davor, `SILVER_PLAY_TO=<abschnitt>` hört dort auf.
- Der Befehl `look` in der Route gibt Figuren, Ausgänge, Klickflächen, Rucksack und nicht umgesetzte Skriptfunktionen aus, bei einem Hänger passiert das von selbst.

## Stand

Der Lauf geht durch bis nach dem Orakel, mit der Weltkarte zurück nach Rain und zu Fuß durch die Taverne in die Kanäle: etwa Takt 49.200 (27 Minuten Spielzeit bei 30 Takten je Sekunde).

| Abschnitt | Inhalt | endet in |
|---|---|---|
| 01_verdante | Vorspiel, Davids Haus, Übungskampf, Überfall durch Fuge | verdante/davhouse |
| 02_dorf | Dorf, Kaserne, Verfolger am Tor | haven/h_torain |
| 03_haven | Höhle, Rebellenlager, Herzog | haven/h_camptp |
| 04_gno | Fackel, Höhle, Grabkammer, Weg nach Gno | gno/entrance |
| 05_bibliothek | Treppe, Hof, Aufzug in den Keller | gno/boilarea |
| 06_keller | Silberschlüssel, Gewölbe, Feuerdämon, Professor und Herzog | gno/teleroom |
| 07_sternwarte | Sternwarte, Aufbruch aus dem Lager | rain/rain_loc |
| 08_rain | Stadt, Turm des Othmar, Orakel | haven/h_orout |
| 09_karte | Reise mit der Weltkarte ins Lager und nach Rain | rain/to_dock |
| 10_kanal | Schlägerei vor der Taverne, durch die Taverne in die Kanäle | rain/adesew07 |

## Wo es hängt

rain/temple (hinter rain/adesew07, auf dem Weg nach rain/ratunder) bleibt in der Zwischenszene (Eingabesystem 2, nach `T_JUGTAV`). Im Raum stehen nmuscles mit 2 Lebenspunkten und mehrere Skaven und Rattenraptoren still. Die Ursache ist nicht untersucht. Vermutung: eine Befehlsliste (@130) greift mit Opcode 12 immer wieder die Stelle an, an der nmuscles steht, und die Engine trifft mit einem Hieb ohne Ziel keine Figur, die dem Angreifer nicht feindlich ist.

Mit 09_karte beginnt die freie Phase (acht Kugeln über die Weltkarte), danach Metalon, Silvers Palast und der Abspann (`docs/module-funktionen.md`, Handlungsablauf). Noch ist keine Kugel im Lauf.

## Hilfen

Heilen nur in 10_kanal (`heal on`, im Lauf einmal in rain/adesew10): David kommt mit wenig Leben und ohne Essen in die Kanäle, der Kampf-Bot verliert gegen die Skaven. Gegner wurden nicht entfernt. Kämpfe führt der Autopilot (`bot on`), die Übungen im Vorspiel macht der Testfahrer nach den Hinweisen des Spiels, er isst Nahrung unter einem Drittel Leben.

06_keller: der Feuerdämon schwebt über dem Becken, die Route schickt David mit `walk` an den Rand neben ihm. Nötig ist das nicht mehr, der Angriffsklick läuft selbst hin (Karte #3502, `docs/module-kampf.md`). Auch seit der Dämon sich wehrt, läuft der Abschnitt ohne Heilen durch. Ein beim Tod des Dämons noch lebender `fimp` stirbt durch 133, erst dann wartet das Raumskript nicht mehr auf Gegner (`docs/module-kampf.md`, "Gegner nach einem Endgegner").

In 10_kanal nimmt die Taverne David das Schwert aus der Hand (`char_remove_magic_and_weapons` in rain/tavern01), der Lauf legt es danach wieder an.

## Behobene Hänger

Adressen beziehen sich auf die GOG-Exe 1.23. Belegt heißt: an der Exe gelesen und durch den Lauf bestätigt.

| Wo | Ursache | Beleg |
|---|---|---|
| Truhen in Davids Haus leer | `global_inventory_p` wurde ignoriert | 0x48d350 |
| haven/havenadd, David stirbt im Gespräch | 201, 218, 207 fehlten | 0x451df0, 0x452020, 0x4a14d0 |
| Höhle, Zwischenszene endlos | `CLICKED_DOOR` blieb stehen | 0x4997d0 |
| Fackel nicht ausrüstbar | Handlungsgegenstände mit Handplatz | 0x513ab0 |
| gno/entouter, Figur läuft dem Skript davon | Gefährten folgten in Zwischenszenen | vermutet |
| Großvater bleibt im alten Raum | Figuren der Heldenliste ohne Gruppenplatz gehen mit | 0x48a4e0 |
| gno/boilarea nach dem Aufzug | jeder Raum beginnt mit Eingabesystem 1 | 0x4fec80, 0x4f5fe0 |
| gno/screen6 wartet auf Bild 29 | Ringbild der Schleifenanimation zählt mit | vermutet (Bildzähler 0x507370) |
| gno/screen6, Dämon nicht angreifbar | Vorsilbe f aus `create_char` ist ein Gegner | 0x48a4e0, 0x506700 |
| gno/screen6 wartet auf den Tod | eine tote Figur hat Zustand 27 | 0x47e490 |
| Dämon fällt ins Becken | Verhalten 2 (Funktion 83) läuft nie | 0x4515c0, 0x457970 |
| gno/screen6 endet nicht | 193 gilt auch für Nebenfiguren an der Tür | 0x4a1280, 0x4abd50 |
| David stirbt in Rain mit 30 Leben | `set_char_lvl` füllt Leben und Magie, Werte aus den Grundwerten | 0x48bea0 |
| Orakel wartet auf das Horn | 155 und 56 fehlten | 0x4d1660, 0x49ced0 |
| rain/tavpass endlos in der Schlägerei | 263 schaltete die KI ein, Befehlsliste ohne Warten (Opcode 4), Gefährten kämpften in der Zwischenszene | 0x468540, 0x467ea0, 0x451260, 0x45fe60 |
| David geht mit 1 Leben in den Überfall | Treffer im Übungskampf kosten nichts | 0x4bb3a0 |

## Gno (Karte #3503)

Zwei Meldungen sind kein Fehler, belegt an den Laufdaten der Räume (Test `game_gno_split_floors`):

- gno/gnostair: die Truhe liegt auf einem eigenen Boden, den man von gno/courtyrd über die Veranda (Ausgang 3 von gnostair) erreicht. Vom oberen Eingang führt kein Weg hinunter. Nachgespielt ab dem Spielstand 04_gno: Truhe geöffnet, 50 Gold, zwei Äpfel, Gemüse.
- gno/gotolift: der Katapult-Imp steht auf einem Sims ohne Verbindung (die Punkte seiner Streife liegen alle darauf). Er ist nur aus der Ferne zu treffen.

Gebaut: 161 (Tyronis und die Truhe in gno/gnolast, Test `game_create_from_preset`), der Blitz von 207 (`game_gate_lightning`), 248 mit Ring, Bild und Name oben rechts (`items_show_received`). Belege in `docs/funktionen.tsv`. Bilder im Ordner der Karte: `gnolast-tyronis-truhe`, `blitz-havenadd-zacken`, `erhalten`.

Vermutet oder vereinfacht: Aussehen des Blitzes (Zacken, Farben); die Exe stellt mehrere Einblendungen in eine Schlange (bis 16), hier ersetzt die neue die alte; der Ablauf in gno/gnolast nach dem Auftritt hängt an der Befehlsliste (263) für Tyronis und ist nicht nachgespielt.

## Offen

- rain/temple hängt (oben). Freie Phase (noch keine Kugel), Metalon, Palast, Abspann: noch nicht gefahren.
- Feuerdämon: die Abwehr gegen Wurfgeschosse (`dbdefend`) fehlt.

## Fehlender Raum winter/inturt (Karte #3501)

winter/turt Ausgang 1 führt nach winter/inturt. Den Raum gibt es nicht; `levels.sct` hat für ihn Wort 12 des Raumsatzes (Byte 0x30) auf 2, nach dem Fehlertext der Exe "Tagged As Deleted In 'Levels.c'". Die Vermutung, das Spiel beende sich, war falsch: `GameSession::tick` fing den Fehler schon ab. Nur lief vorher das Abschlussskript des alten Raums (in winter/turt zählt es den Raumzustand hoch).

Das Original (belegt, GOG 1.23): `load_scene` (0x4fec80) baut den Pfad der PAK und ruft 0x4fdd40; solange sich die Datei nicht öffnen lässt, steht "Please insert Silver CD" auf dem Schirm, ESC beendet das Programm (0x4a93d0). Die Ausgangslogik (0x4aa560, 0x4ab9c0) prüft das Ziel nicht.

Hier (eigene Regel, weil das Spiel nicht enden soll): fehlt die PAK des Zielraums, bleibt es beim laufenden Raum, noch vor dessen Abschlussskript, mit einer Zeile im Protokoll. Test `game_missing_room`.
