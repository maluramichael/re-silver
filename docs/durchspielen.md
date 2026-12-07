# Durchspiel-Lauf

Ein Test spielt das Spiel vom neuen Spiel an in Spielreihenfolge durch, nur mit Handlungen, die auch ein Spieler hat: laufen, Ausgang benutzen, ansprechen, Klickfläche, Gegenstand benutzen und ausrüsten, kämpfen, Dialog beantworten. Kein `debug_goto`, keine gesetzten Skriptvariablen. Karte #3297, Stand 07.12.2026.

## Aufruf

```
SILVER_BACKGROUND=1 .local/bin/silver_test.exe "C:/GOG Games/Silver" playthrough
```

- Test `tests/test_playthrough.cpp`, Route je Abschnitt in `tests/playthrough/NN_name.route` (wird zur Laufzeit gelesen, Änderungen an der Route brauchen keinen Neubau).
- Nach jedem Abschnitt liegt ein Spielstand in `.local/playthrough/NN_name.sav`, der Test lädt ihn gleich wieder. Das Protokoll der Engine steht in `.local/playthrough/playthrough.log`.
- `SILVER_PLAY_FROM=<abschnitt>` beginnt beim Spielstand davor, `SILVER_PLAY_TO=<abschnitt>` hört dort auf.
- `load <abschnitt>` in einer Route macht beim Spielstand jenes Abschnitts weiter (Zweig), `cast <kugel> <figur>` zaubert auf alle passenden Figuren, `door <n>` schließt wie ein Klick mit dem Schlüssel im Rucksack auf.
- Der Befehl `look` in der Route gibt Figuren, Ausgänge, Klickflächen, Rucksack und nicht umgesetzte Skriptfunktionen aus, bei einem Hänger passiert das von selbst.

## Stand

Der Lauf geht in einer Linie vom neuen Spiel bis haven/pathend, etwa Takt 193.000, und holt sieben der acht Kugeln: Säure (Rattengott), Eis (hinter fangus), Feuer (Othias), Leben (Türme des Thadeus), Blitz (Mühle), Erde (Palast im Winter) und Zeit (Ausgrabung). Es fehlt die Kugel des Lichts in Atro; der Schlüssel 65 dafür ist im Rucksack.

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
| 11_tempel | Zwischenszene im Tempel, Wellen aus den Türen, Chronist | rain/temple |
| 12_rattengott | Rattengott, Kugel der Säure aufheben | rain/ratunder |
| 13_faehre | Geldbeutel, Dublone vom Kapitän, erstes Gespräch mit dem Fährmann | rain/rain_w |
| 14_winter | Eishöhlen, Wampas am Hang, fangus, Kugel des Eises | winter/ice_tomb |
| 15_othias | Turm des Othias, Tür mit dem Horn, Kugel des Feuers | rain/inwiztow |
| 16_ventil | Ventil aus adesew01, Wasser in adesew02 ablassen, zu Fuß zum Turm des Thadeus | rain/wizard |
| 17_spires | Türme des Thadeus: Kugel des Lebens, Truhe mit dem Schlüssel 69 | spires/steproom |
| 18_sumpf | zu Fuß zum Feuerbaum (Schlüssel 69), Sumpf, Truhe mit dem Schlüssel 60 | verdante/swamp3 |
| 19_kloster | Mönch, Kräuter aus gno/entrance, Rückblende in der Galerie, Schlüssel 61 | verdante/monkcave |
| 20_muehle | Mühle (Schlüssel 61), Kugel des Blitzes | verdante/mill1 |
| 21_palast | Palast im Winter (Schlüssel 60), Eisdrache, Kugel der Erde, Schlüssel 70 | winter/palace34 |
| 22_chains | Chains (Schlüssel 70), Schlüssel 62 aus mosslink, Herzog befreit, Szene bei der Glaskönigin | winter/palace33 |
| 23_deadgate | Jug als Gefährte, Überfahrt für 300 Gold, Schriftrolle von Scruttocks | deadgate/boneyard |
| 24_grabung | Kugel der Zeit, Pestgegner in haven/pathend, Schlüssel 65 | haven/pathend |

## Wo es hängt

atro/atro8, Königin der Toten (gefahren, nicht gelöst): David läuft mit dem Schlüssel 65 durch das Gräberfeld bis atro8. Wird die Königin besiegt, bleibt die Eingabe auf 2: SCRIPT_11 wartet auf `obj9+12 & 2` (Merker 2 des Ausgangs 0), bevor das Tor aufgeht. In der Exe führt ein Ausgang nur, wenn Merker 2 gesetzt und Merker 1 (verschlossen) und 4 nicht gesetzt sind (`0x4aa560`). Die Engine wertet nur Merker 1 aus, und die Raumfelder von atro8 stehen auf 0. Wo die Exe Merker 2 setzt, ist offen (`0x4fe430` setzt beim neuen Spiel nur Merker 1). Deshalb ist Atro nicht im Lauf: an der Königin vorbeizulaufen ginge nur, weil die Engine das Tor nicht kennt.

Dahinter ist belegt (von Hand gefahren): in atro/atro10 heben die Teleportfelder (153) David auf die obere Ebene, er nimmt die Kugel des Lichts, und mit allen acht Kugeln steht haven/h_camptp auf Zustand 9.

Danach, noch nicht gefahren: haven/h_camptp (Gespräch mit dem Herzog, ACT_9), Metalon, Silvers Palast, Finale (die Endkämpfe selbst laufen im Test `story_final_battles`), Abspann.

Weltkarte: sie reist nur zu besuchten Räumen. Die Routen laufen deshalb ab verdante/davhouse zu Fuß in den Sumpf und zur Ausgrabung.

## Hilfen

Heilen ist in 10_kanal bis 14_winter, 16_ventil, 17_spires und 22_chains bis 24_grabung erlaubt (`heal on`), gebraucht wurde es im Lauf je einmal in rain/to_gate, rain/raythird, rain/temple und rain/ratunder: David kommt mit wenig Leben und ohne Essen in die Kanäle, der Kampf-Bot verliert gegen die Skaven. Gegner wurden nicht entfernt. Kämpfe führt der Autopilot (`bot on`), die Übungen im Vorspiel macht der Testfahrer nach den Hinweisen des Spiels, er isst Nahrung unter einem Drittel Leben.

06_keller: der Feuerdämon schwebt über dem Becken, die Route schickt David mit `walk` an den Rand neben ihm. Nötig ist das nicht mehr, der Angriffsklick läuft selbst hin (Karte #3502, `docs/module-kampf.md`). Ohne Hilfe (Karte #3516): David isst vor dem Kampf die zwei Stücke Gemüse aus dem Rucksack (`use 40`). Die Höhe spielt in gno/screen6 keine Rolle (gemessen: David bei y 625, Dämon bei 640). Vermutet: die frühere eigene Regel aus d220742 hatte nur den Verlauf der Kämpfe davor verschoben. Sie ist durch die Regel der Exe ersetzt. Ein Feuerball nimmt weiter knapp die halbe Lebensleiste; die Schadensformel der Exe `0x495c10` rechnet mit Werten und Stufe des Zaubernden und ist nicht nachgebaut. Ein beim Tod des Dämons noch lebender `fimp` stirbt durch 133, erst dann wartet das Raumskript nicht mehr auf Gegner (`docs/module-kampf.md`, "Gegner nach einem Endgegner").

Der Kampf-Bot bleibt an Gegnern hängen, die er nicht erreicht (Galerie in spires/steproom, Schützen in rain/cld_rd_3). Die Routen schalten ihn dort ab und zaubern.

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
| rain/temple, Zwischenszene endlos | Hiebe trafen nur Feinde: ein Gegner trifft auch Neutrale; 226 (Opcode 12) und 234 fehlten | 0x47fc70, 0x484490, 0x4a17a0, 0x4ca130 |
| rain/temple, zweite Welle und Chronist fehlen | der verbündete Großvater zählte als Gegner | 0x4c8060, 0x506700 |
| rain/ratunder, Kampf endet nicht | 166 (Befehlsliste auf Halt) fehlte | 0x4683e0 |
| rain/ratunder, Kugeln werden nicht gezählt | 66 fehlte | 0x4f22f0 |
| winter/icecave4, Zwischenszene mit fangus endlos | 83 mit Verhalten 6 und 101 mit Feld 2 fehlten | 0x454960 |
| winter/icecave4, Kampf am Hang ohne Treffer | der Angriffsabstand zählte nur in der Ebene, die Höhengrenze war ein fester eigener Wert | 0x4db180, 0x483aa0, 0x493720 |
| alle Schlösser offen ab haven/havenadd | `open_all_doors` galt als Generalschlüssel; die Mühle und der Weg nach Chains standen deshalb offen | 0x505760, 0x4aa560, 0x4fe1d0 |
| rain/inwiztow, Othias gibt keine Kugel | 20 (`char_drop_item`) fehlte | 0x50ea00 |
| winter/ice_tomb, Kugel des Eises unerreichbar hoch | ein Klick auf einen liegenden Gegenstand setzte `clicked_character` nicht, das Skript wartet darauf und holt die Kugel herunter | 0x49a4e0, 0x498e70 (clicked_character = 0x6d39ec, gelesen in 295 bei 0x4a2970) |
| Szenen mit Wartezeit blieben stehen (251 Aufrufstellen) | Zeitgeber 213, 297, 298 fehlte | 0x4a1570, 0x4a2b20, 0x4a2b40 |
| monarea/gallery2, Reuben lässt den Schlüssel nicht fallen | 179 fehlte | 0x49fa90 |
| winter/palace33, Zwischenszene mit dem Eisdrachen endlos | Verhalten 11 (83) fehlte: das Skript wartet auf KI-Zustand 4 und darauf, dass der tote Drache den Raum verlässt | 0x4589c0, 0x45a3c0 |
| winter/palace33 nach Chains, Spieler kommt nicht wieder an die Reihe | 146 (`create_char_through_door`) fehlte | 0x49f1f0 |
| rain/tavern01, Lebensleiste nach der Schlägerei bei 100000 | Lebenspunkte über dem Maximum hoben es an; die Exe führt es in einem eigenen Feld | 0x48bea0 (+28, +36) |
| atro/atro10, Kugel des Lichts unerreichbar | Teleportfelder (153) fehlten | 0x50c950, 0x50ca20 |

## Gno (Karte #3503)

Zwei Meldungen sind kein Fehler, belegt an den Laufdaten der Räume (Test `game_gno_split_floors`):

- gno/gnostair: die Truhe liegt auf einem eigenen Boden, den man von gno/courtyrd über die Veranda (Ausgang 3 von gnostair) erreicht. Vom oberen Eingang führt kein Weg hinunter. Nachgespielt ab dem Spielstand 04_gno: Truhe geöffnet, 50 Gold, zwei Äpfel, Gemüse.
- gno/gotolift: der Katapult-Imp steht auf einem Sims ohne Verbindung (die Punkte seiner Streife liegen alle darauf). Er ist nur aus der Ferne zu treffen.

Gebaut: 161 (Tyronis und die Truhe in gno/gnolast, Test `game_create_from_preset`), der Blitz von 207 (`game_gate_lightning`), 248 mit Ring, Bild und Name oben rechts (`items_show_received`). Belege in `docs/funktionen.tsv`. Bilder im Ordner der Karte: `gnolast-tyronis-truhe`, `blitz-havenadd-zacken`, `erhalten`.

Vermutet oder vereinfacht: Aussehen des Blitzes (Zacken, Farben); die Exe stellt mehrere Einblendungen in eine Schlange (bis 16), hier ersetzt die neue die alte; der Ablauf in gno/gnolast nach dem Auftritt hängt an der Befehlsliste (263) für Tyronis und ist nicht nachgespielt.

## Offen

- Merker 2 und 4 der Ausgänge werden nicht ausgewertet (siehe "Wo es hängt"); so lassen sich auch Räume während eines Endkampfs verlassen (winter/palace33 setzt dafür 16).
- Eisdrache: Flüge, eigene Angriffe und das Vereisen der Gefährten (`0x48cf20`) fehlen, er kämpft mit der eigenen KI.
- deadgate/boneyrd3 wartet ohne Gefährten für immer (das Skript lässt nur einen Gefährten sprechen). Ob das Original dort ebenso hängt, ist nicht geprüft.
- Teleportfelder: der Effekt der Exe (`0x50c5e0`) fehlt, der Held steht sofort am Ziel; "nur beim Betreten" ist eigene Regel gegen das Hin und Her.
- winter/palace34: die Kugel der Erde steht mit Anzahl 3488 im Rucksack (viertes Argument von 154 ist dort eine Adresse).
- Der Kampf-Bot bleibt auch in rain/rayjoin, chains/hall, chains/cells und deadgate/shipdock an unerreichbaren Gegnern hängen, die Routen schalten ihn auf den Wegen ab.
- fangus bewacht in der Exe die Tür und hat eigene Angriffe und einen eigenen Tod; hier kämpft er mit der eigenen KI. Rest der freien Phase (noch drei Kugeln), Metalon, Silvers Palast, Abspann: noch nicht gefahren.
- verdante/swamp3: Truhe geplündert, ob der Endkampf dort vollständig abläuft, ist nicht geprüft (308 fehlt).
- winter/ice_tomb: die Effekte über dem Sarg laufen weiter (303 fehlt).
- monarea/gallery1 und gallery2: Gefährten gehen mit in die Rückblende, 241 (Durchsichtigkeit) und der Blitz von 179 fehlen.
- Schaden des Feuerballs in gno/screen6: Formel `0x495c10` nicht nachgebaut.
- rain/inwiztow: 85 (`char_use_item_type`) und 231 (`char_cast_at_pos`) fehlen, Othias zaubert nicht sichtbar.
- Befehlslisten: Opcode 34 braucht 149 (Figurenton, nicht umgesetzt), Opcode 27 spielt nur das Sprungbild und versetzt die Figur nicht.
- Eine Kugel im Rucksack wird jetzt der Magie gemeldet (eigene Lösung). Der Lauf zaubert nicht, das ist ungeprüft; abgegebene Kugeln (97, 142) bleiben bekannt.
- Befehlslisten: Opcode 37 (aufheben) geht sofort weiter, die Exe wartet, bis der Gegenstand nicht mehr am Boden liegt (0x467e50).
- 308 (Ende des Endkampfs) ist nicht umgesetzt, 211 (`randomize_int`) schließt in der Exe die Obergrenze aus (0x4da200), die Engine schließt sie ein.
- rain/river: zwei Türflächen tragen die Ausgangsnummer 3 mit verschiedenen Zielen, die Engine nimmt immer die erste. Was das Original tut, ist nicht geprüft.
- Feuerdämon: die Abwehr gegen Wurfgeschosse (`dbdefend`) fehlt.

## Fehlender Raum winter/inturt (Karte #3501)

winter/turt Ausgang 1 führt nach winter/inturt. Den Raum gibt es nicht; `levels.sct` hat für ihn Wort 12 des Raumsatzes (Byte 0x30) auf 2, nach dem Fehlertext der Exe "Tagged As Deleted In 'Levels.c'". Die Vermutung, das Spiel beende sich, war falsch: `GameSession::tick` fing den Fehler schon ab. Nur lief vorher das Abschlussskript des alten Raums (in winter/turt zählt es den Raumzustand hoch).

Das Original (belegt, GOG 1.23): `load_scene` (0x4fec80) baut den Pfad der PAK und ruft 0x4fdd40; solange sich die Datei nicht öffnen lässt, steht "Please insert Silver CD" auf dem Schirm, ESC beendet das Programm (0x4a93d0). Die Ausgangslogik (0x4aa560, 0x4ab9c0) prüft das Ziel nicht.

Hier (eigene Regel, weil das Spiel nicht enden soll): fehlt die PAK des Zielraums, bleibt es beim laufenden Raum, noch vor dessen Abschlussskript, mit einer Zeile im Protokoll. Test `game_missing_room`.
