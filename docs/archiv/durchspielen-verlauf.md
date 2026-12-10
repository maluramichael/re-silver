# Durchspiel-Lauf: Verlauf (Messungen und behobene Hänger)

Ausgelagert aus `docs/durchspielen.md`.

## Messungen (Karte #3823)

Vor der Karte, 10.12.2026, Startwerte 1 bis 5 mit der alten Taktik (nur Schlagen): 1 und 2 grün mit je einer Heilung (gno/screen2 und screen4), 3 und 4 fielen in 05_bibliothek (David geht mit 26 von 96 Lebenspunkten in den Hinterhalt der Imps in gno/entrance: die Soldaten in verdante/barabott und exbarrac nehmen ihm 50 bis 70 Punkte, bis zur Stufe nach dem Feuerdämon heilt nichts außer Essen), 5 in 25_grabung (`take 63`: die Pestgegner waren nicht besiegt). Der Vorgabewert 1 endete dabei im Takt 353926, wie vor dem Schalter.

Danach, nach Taktik, Truhen-Wiederholung, `eat` und den Routenänderungen (Startwert 1 bis 20, je ganzer Lauf, null Hilfen): 19 von 20 grün, Takte 342790 bis 351806. Rot ist Startwert 9: David stirbt in 06_keller am Feuerdämon (am Eingang von gno/screen6 69 von 96 Lebenspunkte). Dessen Feuerbälle gehen durch `take_damage`, Ausweichen und Schild helfen nicht (`docs/module-kampf.md`), und mehr als 96 Lebenspunkte hat David erst nach der Stufe, die das Skript nach dem Dämon setzt. Offen, der Lauf ist dort vom Würfel abhängig.

Wo die anderen Läufe fielen und was daran geändert wurde (alles belegt am Lauf, jeweils neu gemessen):

- 25_grabung: die Pestgegner in haven/path töteten bei den Startwerten 13 und 15 die Gruppe, solange nur der Blocker-Schlag gegen sie lief. Die Route zaubert dort jetzt Feuer (`cast 0 fplguemen`), danach waren die Teilläufe dieses Abschnitts aus den Ständen aller 16 Startwerte grün. Mit der Änderung fiel Startwert 5 einmal beim Pestboss in haven/pathend (`take 63` ohne Schlüssel, Jug und Cagen tot); seit `eat` vor dem Abschnitt ist er grün.
- 23_chains, chains/arches: nach der Spülung steigt ein zweiter Schütze (`fgroad`) auf den Balkon. Die Route zaubert jetzt auch danach (`cast 0 fgroad`); ein Held, der dort auf einem Punkt stehen blieb (siehe `docs/module-kampf.md`, Wiederholung des Angriffsklicks), erschoss die Schützen nie.
- 05_bibliothek: die Truhe mit dem Gold in gno/gnostair öffnete sich nicht, wenn ein Treffer David unterwegs unterbrach (Startwert 1); der Fahrer klickt sie jetzt bis zu viermal an. Ohne dieses Gold hatte David nach der Dublone nur 20 Gold, und 13_faehre meldete "die Glocke schwingt nicht" (`ring 3`); dass der Alte den Glockencode deshalb nicht verkaufte, ist vermutet (30 Gold, nicht an seinem Skript nachgeprüft).
- Teilläufe mit `SILVER_PLAY_FROM` würfeln anders als der volle Lauf (Taktzähler des Autopiloten): wer eine Route ändert, glaubt es erst am vollen Lauf.

## Messungen (Karte #3842)

Ausgangslage: von den Startwerten 1 bis 20 fiel 9 in 06_keller am Feuerdämon (Held tot, Lauf von #3823). Gemessen und geändert, nur im Autopiloten und in den Routen, die Regeln der Engine sind unverändert (Einzelheiten und Belege in `docs/kampf/bosse.md`, "Feuerdämon"):

- Beim Angriff auf ein Ziel (`attack`) zählt für das Ausweichen nur der Schwung des Ziels. Vorher hielten Imps (1 bis 2 Lebenspunkte je Biss) David vom Hieb auf den Dämon ab. Allein das brachte 18 von 20 Startwerten durch 06_keller (9 und 10 rot).
- Der Held tritt geraden Feuerbällen seitlich aus dem Weg (`Autopilot::sidestep`): 19 von 20.
- Er schlägt zuerst die Imps in 200 Einheiten Nähe, die seinen Hieb aufs Ziel unterbrechen (`Playthrough::harasser`): 20 von 20, danach 50 von 50 (Startwerte 1 bis 50 bis `06_keller`).
- Vollläufe: danach fiel Startwert 10 in 23_chains (`take 68`, Jug und Cagen waren tot, Fuge lebte, David schlug nicht selbst zu). Die Route lässt David dort mit dem Kampf-Bot auf Fuge los (`bot on`, `fight`): Startwerte 1 bis 35 laufen im Vollauf bis zum Abspann, alle ohne Hilfe.
- Die Taktik hängt wie die von #3823 an zwei eigenen Regeln der Engine: Ausweichen verhindert den Schaden einer Hiebanimation, und ein gerader Feuerball trifft nur, wer beim Einschlag am Zielpunkt steht. Sie ändern sich nicht mit dem Startwert, wären aber im Original zu prüfen.
- Knapp bleibt der Dämon weiter: Startwert 9 überlebte ihn zunächst mit einem Lebenspunkt, bevor die Imps zuerst fielen.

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
| gno/boilarea, Tür zum Hauswart ging ohne Anlauf | Ausgänge führten trotz Merker 16; ganze Türregel gebaut | 0x4ab1e0, 0x4aa4b0, 0x4aa560, 0x4fdc50 |
| rain/tavern01, Kapitän fragt endlos weiter | 295 galt, solange `clicked_character` stand; es gilt nur im Gespräch, das der Klick begonnen hat | 0x4a2970, 0x49d240 |
| rain/overarch, David bleibt über dem Gegner stehen | Annäherung zielte auf einen Punkt der geraden Linie auf der falschen Ebene und schlug in der Höhe vorbei | eigene Wegwahl, Höhenprüfung nach 0x493720 |
| winter/palace34, Kugel der Erde mit Anzahl 3488 | viertes Argument von 154 ist dort eine Datenadresse; eine Menge haben nur stapelbare Dinge | vermutet (Exe 0x4d1430 legt das Wort im Gegenstand ab) |
| rain/wizard bis verdante/firetree | der Klick auf eine verschlossene Tür schloss auf und führte gleich durch, die Szene am Feuerbaum (und damit Merker 16 an Ausgang 1) lief nie zu Ende | 0x4aa560, 0x4fe110 |
| rain/ray_sec, Gitter bleibt zu | `global_collision_type` wurde nie gesetzt: ein Geschoss, das eine Fläche der Art 18 bis 25 durchstößt, schreibt ihre Art hinein | 0x492930, 0x4952e0, 0x474d50; Zauber sind dieselben Geschosse (0x475eb0) |
| David nach lmetalon/black_in ohne Schwert | 104 und 125 (Ausrüstung merken und wieder anlegen) fehlten; die Exe merkt vier Plätze, hier alles Angelegte | 0x5135d0, 0x5136c0 |
| palace/s_room_2, Tastenrätsel bliebe stehen | Steuerwort 0 hielt eine laufende Raumanimation nicht an; die drei Animationen liefen beim Betreten durch statt auf Bild 2 zu warten (Spielstand 21) | 0x506f10 |
| chains/chain, nach Fuge steht die Eingabe | 52 (`char_stay_behind`) fehlte: nach der Trance beim Mönch blieben die Gefährten weg, das Skript braucht einen zweiten Helden | belegt 0x4cca00 (Eintrag mit Gebiet und Raum); Rückkehr in die Gruppe vermutet |

## Gno (Karte #3503)

Zwei Meldungen sind kein Fehler, belegt an den Laufdaten der Räume (Test `game_gno_split_floors`):

- gno/gnostair: die Truhe liegt auf einem eigenen Boden, den man von gno/courtyrd über die Veranda (Ausgang 3 von gnostair) erreicht. Vom oberen Eingang führt kein Weg hinunter. Nachgespielt ab dem Spielstand 04_gno: Truhe geöffnet, 50 Gold, zwei Äpfel, Gemüse.
- gno/gotolift: der Katapult-Imp steht auf einem Sims ohne Verbindung (die Punkte seiner Streife liegen alle darauf). Er ist nur aus der Ferne zu treffen.

Gebaut: 161 (Tyronis und die Truhe in gno/gnolast, Test `game_create_from_preset`), der Blitz von 207 (`game_gate_lightning`), 248 mit Ring, Bild und Name oben rechts (`items_show_received`). Belege in `docs/funktionen.tsv`. Bilder im Ordner der Karte: `gnolast-tyronis-truhe`, `blitz-havenadd-zacken`, `erhalten`.

Vermutet oder vereinfacht: Aussehen des Blitzes (Zacken, Farben); die Exe stellt mehrere Einblendungen in eine Schlange (bis 16), hier ersetzt die neue die alte; der Ablauf in gno/gnolast nach dem Auftritt hängt an der Befehlsliste (263) für Tyronis und ist nicht nachgespielt.

## Fehlender Raum winter/inturt (Karte #3501)

winter/turt Ausgang 1 führt nach winter/inturt. Den Raum gibt es nicht; `levels.sct` hat für ihn Wort 12 des Raumsatzes (Byte 0x30) auf 2, nach dem Fehlertext der Exe "Tagged As Deleted In 'Levels.c'". Die Vermutung, das Spiel beende sich, war falsch: `GameSession::tick` fing den Fehler schon ab. Nur lief vorher das Abschlussskript des alten Raums (in winter/turt zählt es den Raumzustand hoch).

Das Original (belegt, GOG 1.23): `load_scene` (0x4fec80) baut den Pfad der PAK und ruft 0x4fdd40; solange sich die Datei nicht öffnen lässt, steht "Please insert Silver CD" auf dem Schirm, ESC beendet das Programm (0x4a93d0). Die Ausgangslogik (0x4aa560, 0x4ab9c0) prüft das Ziel nicht.

Hier (eigene Regel, weil das Spiel nicht enden soll): fehlt die PAK des Zielraums, bleibt es beim laufenden Raum, noch vor dessen Abschlussskript, mit einer Zeile im Protokoll. Test `game_missing_room`.
