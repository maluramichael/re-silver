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

Der Hauptweg geht durch die Kanäle zum Tempel und zum Rattengott (Kugel der Säure), zum Fährmann und mit der Weltkarte in die Eishöhlen im Winter: etwa Takt 68.500. Ein Zweig ab dem Spielstand von 13_faehre holt die Kugeln des Feuers und des Lebens und endet bei etwa Takt 94.100 (52 Minuten Spielzeit bei 30 Takten je Sekunde).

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
| 14_winter | Eishöhlen, Wampas am Hang | winter/icecave4 |
| 15_othias | Zweig ab 13_faehre: Turm des Othias, Tür mit dem Horn, Kugel des Feuers | rain/inwiztow |
| 16_ventil | Ventil aus adesew01, Wasser in adesew02 ablassen, zu Fuß zum Turm des Thadeus | rain/wizard |
| 17_spires | Türme des Thadeus: Kugel des Lebens, Truhe mit dem Schlüssel 69 | spires/steproom |

## Wo es hängt

Der Endgegner fangus in winter/icecave4 hängt nicht mehr (Karte #3509, `docs/module-kampf.md`). Die Route endet noch davor; geprüft mit diesen Zeilen vor `bot off` in 14_winter, der Lauf kommt damit nach winter/ice_tomb und gno/entrance steht auf Zustand 4:

    door 1
    wait 100
    free 8000
    attack fangus 20000
    wait 800
    free 8000
    state gno/entrance 4 3000
    go winter/ice_tomb
    free 8000

An fangus hängen (belegt an den Skripten, nicht gefahren): winter/ice_tomb (Kugel des Eises) und die Überfahrt mit dem Fährmann (gno/entrance Skript 17 setzt rain/cld_rd_3 auf Zustand 3). Den Turm des Thadeus erreicht man auch ohne ihn: das Ventil schaltet cld_rd_3 auf Variante 1 mit einem Ausgang nach rain/wizard (16_ventil).

## Freie Phase: was vor fangus offen ist

Belegt an `chars/door_key.sct` und den Raumdaten (die Schlösser setzt `0x4fe430` beim neuen Spiel):

| Ziel | Schloss auf dem Weg | Schlüssel liegt in |
|---|---|---|
| Sumpf und Kloster | verdante/firetree Ausgang 1 (69) | spires/steproom (im Lauf) |
| Palast im Winter (Kugel der Erde in palace34) | winter/cliffsa Ausgang 1 (60) | verdante/swamp3 |
| Chains | rain/jack2 Ausgang 2 (70) | winter/palace34 |
| Mühle (verdante/mill1, Kugel 3, Blitz) | verdante/outermil Ausgang 0 (61) | monarea/gallery2, Rückblende aus verdante/monkcave |
| Atro | deadgate/boneyard Ausgang 1 (65) | haven/pathend |

Die Rückblende verlangt Gegenstand 105. Den gibt nur gno/entrance Skript 19, und das läuft in Zustand 5, den verdante/monkcave Skript 5 setzt (belegt an den Skripten): die Mühle braucht fangus nicht, der Weg ist vermutlich Sumpf, monkcave, gno/entrance, wieder monkcave, Rückblende. Nach Deadgate führt die Überfahrt aus verdante/dockside, deren Zustand erst chains/cells setzt; haven/dig (Kugel der Zeit) liegt hinter haven/pondend, das deadgate/boneyard umschaltet. Daraus folgt die vermutete Reihenfolge ohne fangus: firetree, Kloster und Mühle, swamp3, Palast im Winter, Chains, Deadgate, dann dig und Atro. Der Weg dorthin führt über die Ausgänge winter/snow, pass, bridges, statues und cliffsa, nicht durch die Eishöhlen.

Mit 09_karte beginnt die freie Phase (acht Kugeln über die Weltkarte), danach Metalon, Silvers Palast und der Abspann (`docs/module-funktionen.md`, Handlungsablauf). Im Lauf sind drei Kugeln: Säure im Hauptweg, Feuer und Leben im Zweig.

## Hilfen

Heilen ist in 10_kanal bis 14_winter, 16_ventil und 17_spires erlaubt (`heal on`), gebraucht wurde es im Lauf je einmal in rain/rayfive, rain/ratunder und spires/la_corri: David kommt mit wenig Leben und ohne Essen in die Kanäle, der Kampf-Bot verliert gegen die Skaven. Gegner wurden nicht entfernt. Kämpfe führt der Autopilot (`bot on`), die Übungen im Vorspiel macht der Testfahrer nach den Hinweisen des Spiels, er isst Nahrung unter einem Drittel Leben.

06_keller: der Feuerdämon schwebt über dem Becken, die Route schickt David mit `walk` an den Rand neben ihm. Nötig ist das nicht mehr, der Angriffsklick läuft selbst hin (Karte #3502, `docs/module-kampf.md`). Seit der Dämon sich wehrt, braucht der Kampf Hilfe (`heal full`, im Lauf fünfmal in gno/screen6). Gemessen ohne Hilfe: David kommt mit 42 von 96 Leben in den Raum, die Imps des Raums nehmen 4, der erste Feuerball 45. Die Route weicht nicht aus und isst erst unter einem Drittel. Wie hoch der Schaden im Original ist, ist offen (Formel `0x495c10`). Gegenprobe vom neuen Spiel an: ohne die Höhenregel beim Heranlaufen (Commit d220742) läuft der Abschnitt ohne Hilfe durch. Ob die Regel in gno/screen6 selbst wirkt oder nur den Verlauf der Kämpfe davor verschiebt (05_bibliothek endet mit ihr 102 Takte später), ist nicht untersucht. Ein beim Tod des Dämons noch lebender `fimp` stirbt durch 133, erst dann wartet das Raumskript nicht mehr auf Gegner (`docs/module-kampf.md`, "Gegner nach einem Endgegner").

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
| winter/icecave4, Kampf am Hang ohne Treffer | in der Ebene in Reichweite, in der Höhe nicht: niemand ging näher heran | eigene Regel |
| alle Schlösser offen ab haven/havenadd | `open_all_doors` galt als Generalschlüssel; die Mühle und der Weg nach Chains standen deshalb offen | 0x505760, 0x4aa560, 0x4fe1d0 |
| rain/inwiztow, Othias gibt keine Kugel | 20 (`char_drop_item`) fehlte | 0x50ea00 |

## Gno (Karte #3503)

Zwei Meldungen sind kein Fehler, belegt an den Laufdaten der Räume (Test `game_gno_split_floors`):

- gno/gnostair: die Truhe liegt auf einem eigenen Boden, den man von gno/courtyrd über die Veranda (Ausgang 3 von gnostair) erreicht. Vom oberen Eingang führt kein Weg hinunter. Nachgespielt ab dem Spielstand 04_gno: Truhe geöffnet, 50 Gold, zwei Äpfel, Gemüse.
- gno/gotolift: der Katapult-Imp steht auf einem Sims ohne Verbindung (die Punkte seiner Streife liegen alle darauf). Er ist nur aus der Ferne zu treffen.

Gebaut: 161 (Tyronis und die Truhe in gno/gnolast, Test `game_create_from_preset`), der Blitz von 207 (`game_gate_lightning`), 248 mit Ring, Bild und Name oben rechts (`items_show_received`). Belege in `docs/funktionen.tsv`. Bilder im Ordner der Karte: `gnolast-tyronis-truhe`, `blitz-havenadd-zacken`, `erhalten`.

Vermutet oder vereinfacht: Aussehen des Blitzes (Zacken, Farben); die Exe stellt mehrere Einblendungen in eine Schlange (bis 16), hier ersetzt die neue die alte; der Ablauf in gno/gnolast nach dem Auftritt hängt an der Befehlsliste (263) für Tyronis und ist nicht nachgespielt.

## Offen

- fangus bewacht in der Exe die Tür und hat eigene Angriffe und einen eigenen Tod; hier kämpft er mit der eigenen KI. Freie Phase (noch fünf Kugeln), Metalon, Silvers Palast, Abspann: noch nicht gefahren.
- Nächster Schritt des Zweigs: verdante/firetree mit Schlüssel 69, dann Kloster und Mühle, swamp3 und der Palast im Winter.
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
