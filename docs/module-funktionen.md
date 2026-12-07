# Modul Funktionen: Bedeutung der Skriptfunktionen, Wege durch das ganze Spiel

Stand 02.12.2026, GOG-Fassung 1.23 deutsch (Build 22789). Ziel: Meilenstein 8 (ganzes Spiel durchspielbar). Ergebnis ist Wissen, kein Engine-Code: diese Doku, die Tabelle `docs/funktionen.tsv` (alle 313 Funktionsnummern) und der Test `tests/test_function_survey.cpp` (Filter `function_survey`), der die tragenden Befunde an den Spieldaten prüft. Namen in `engine/script/game_api.h` und `functions.cpp` sind bewusst nicht geändert; die vorgeschlagenen Namen gehören beim Zusammenführen in die Tabelle der Engine.

"Belegt" heißt: steht im Test `function_survey` (eigener Leser, alle 461 Dateien) oder ist durch einen eindeutigen Text in den Spieldaten gestützt (Logtext, Dateiname), Fundstelle genannt. "Vermutet" heißt: Deutung aus dem Zusammenhang der Fundstellen ohne solchen Beleg. "Offen" heißt: unklar oder nie aufgerufen.

## Quellen und Vorgehen

- Spieldaten: alle 461 `.sct` über den eigenen Leser (`engine/assets/script`), Raumarchive (Ausgänge, Böden), `levels/levels.sct`, `levels/map.sct`, `silver/intro`.
- silver-reversing-sct (nadavshemesh, `b4a1a8d`, ohne Lizenz, nur gelesen): Übersetzungen `out/*.tsct` zum Lesen der Zusammenhänge, Katalog `docs/catalog/functions.md`, `func_refs/*.md`, `gamevars.md`, `items.md`. In den Übersetzungen heißen unbenannte Funktionen `func_<hex>` (zum Beispiel `func_e6` = 230, `func_116` = 278); die Variablennamen dort (`DAVID`, `init_position`) hat silver-sct selbst vergeben. Nichts ausgeführt, nichts übernommen.
- Handbuch `manual.pdf`: Einleitung S. 3 (Welt Jarrah als Rad mit Haven als Nabe, Silvers Palast auf der Blutinsel Metalon, Fuge, Glass und Winter, David und Jennifer in Verdante), Inventar und Karte ("a map of Jarrah is given to the heroes ... can be used to travel between locations you have already visited"), die 8 magischen Orbs.
- Erhebung mit Python über die Übersetzungen (Skripte im Scratchpad, nicht im Repo): je Funktion Argumentarten, Nutzung der Rückgabe, Nachbarfunktionen, Logtexte und Bedingungsketten (welcher Raumzustand führt zur Fundstelle). Achtung: diese Erhebung übersieht Aufrufe der Form `call ! f(...)`; Aufrufzahlen in der Tabelle kommen deshalb aus dem eigenen Leser (`SILVER_SURVEY=1`).

Die Deutung der 313 Nummern ist in vier Bereichen parallel entstanden (0 bis 79, 80 bis 159, 160 bis 239, 240 bis 312) und dann zusammengeführt; die Funktionen für Räume, Reisen und Filme sind hier im Text begründet.

Stand der Tabelle: 35 belegt, 193 vermutet, 85 offen (darunter die 32 nie aufgerufenen). Von den 187 aufgerufenen Funktionen ohne Katalognamen haben 134 einen Namensvorschlag (21 belegt, 113 vermutet), 53 bleiben offen. Sechs Katalognamen passen nach den Fundstellen nicht und sind ersetzt: 7 `save_room_memory` (speichert beliebige Werte, nicht nur Lagen), 48 `find_party_item` (sucht bei den Helden, erzeugt nichts), 216 `load_room_memory`, 227 `chars_face_each_other`, 279 `set_room_cleared`, 287 `scroll_to_pos_at_speed`.

Spalten von `docs/funktionen.tsv`: `nr`, `vorgeschlagener_name`, `argumente`, `rückgabe` (`-` = nie genutzt), `gruppe`, `beleg`, `fundstellen_kurz` (Aufrufzahl aus dem eigenen Leser, typische Räume), `bedeutung` (mit Grund der Deutung).

## Test `function_survey`

```
silver_test.exe <spiel> function_survey              Prüfungen (etwa 5 s)
set SILVER_SURVEY=1 & silver_test.exe <spiel> function_survey   dazu alle Raumwechsel, Karte, Gebietsgrenzen, Argumentarten je Funktion
```

Belegt (alle Prüfungen bestanden):

| Prüfung | Ergebnis |
|---|---|
| Erhebung | 461 Dateien, 20.733 Aufrufe (wie `vm_function_table`) |
| Raumnamen | alle 243 Gebiet/Raum-Paare in 77, 113, 124, 130, 192, 193, 230, 278, 279, 280 sind Raumordner |
| PAK-Variante | alle 38 Werte n > 0 von 280 und vom Raumfeld +4 treffen ein vorhandenes `rep<n>.pak`; 25 der 26 Räume mit Varianten werden so umgeschaltet (nie: `rain/scaledwn`) |
| Filme | alle 4 Namen von 203 sind Dateien in `silver/intro` |
| Raumwechsel 230 | 45 Aufrufe; 42 von 44 festen Lagen liegen auf einem Boden des Zielraums (30 Einheiten), Ausnahmen: dockside nach davhouse 50 Einheiten, s_throne nach nether 1.094 Einheiten vom nächsten Boden |
| Raumzustand | das vierte Argument von 230 ist in 44 von 44 Fällen ein Wert, den das Skript des Zielraums für `room_state` abfragt; das dritte von 278 in 58 von 63 |
| 279 | alle 6 Räume, die `is_room_cleared == 2` abfragen, bekommen von 279 den Wert 2 |
| Weltkarte | 29 Orte, alle mit Raumordner |
| Erreichbarkeit | siehe unten; von den Raumordnern in `levels.sct` bleiben nur 2 unerreichbar |

## Raumsatz in levels.sct (Raumfelder)

Ergänzt `docs/module-navigation.md` und `docs/module-spiel.md`. Je Raum 16 Wörter: Name, dann 15 Wörter, die als Raumfelder (`scene_info_p`, Zeiger 9, Versätze in Byte) gelesen und geschrieben werden.

| Wort | Versatz | Anfangswert | Bedeutung | Stand |
|---|---|---|---|---|
| 1 | +4 | 0 (alle 397) | PAK-Variante: 0 `<raum>.pak`, n `rep<n>.pak` | belegt (Test PAK-Variante); 22 Zuweisungen im eigenen Raum, 280 von außen |
| 2 | +8 | 1 (alle) | `room_state`, in den Logtexten der Entwickler "act" ("act1" in davhouse, "set haven pondend to act3" vor 278(haven, pondend, 3) in deadgate/boneyard) | belegt |
| 3 bis 8 | +12 bis +32 | meist 0 | freie Raumvariablen, die nur der Raum selbst schreibt (128 Zuweisungen) | vermutet |
| 11 | +44 | 0 | `is_room_cleared`: 1 erledigt (270 Zuweisungen im eigenen Raum laut Test, in den Übersetzungen 260-mal der Wert 1, 2-mal 0), 2 zweite Fassung (6 Räume in Gno fragen `== 2` ab), 279 schreibt es von außen | belegt (Test 279) |
| 12 | | 0 oder 2 (133 Räume) | offen; 2 vor allem bei Räumen ohne Ordner (vermutet gestrichene Räume) | offen |
| 13, 14 | | meist 0, sonst 50 bis 220 und 5 bis 35 (44 Räume) | offen (vermutet Gegnerdichte, vergleiche `room_monster_percent`) | offen |

Folgerung für die Engine: `GameVars` muss je Raum alle 15 Wörter halten (macht der Spielkern schon) und beim Betreten das PAK nach Wort 1 wählen; bisher lädt er immer `<raum>.pak`.

## Raumwechsel, Reisen, Filme, Spielende

| Nr | Vorschlag | Argumente | Stand | Begründung |
|---|---|---|---|---|
| 230 | `change_scene` | (gebiet, raum, &lage x,y,z, zielzustand) | belegt | Test: Ziel ist ein Raumordner, Lage auf dem Boden des Ziels, Zielzustand wird dort abgefragt. Zielzustand gleich `get_room_state(ziel)` (130) heißt "Zustand behalten" (atro/atro4) |
| 278 | `set_room_state` | (gebiet, raum, zustand) | belegt | Logtext in deadgate/boneyard, Test 58 von 63 |
| 130 | `get_room_state` | (gebiet, raum) | vermutet | Vergleiche passen zu den Zuständen der Zielräume; Wert geht in atro4 als Zielzustand an 230 |
| 279 | `set_room_cleared` | (gebiet, raum, 0, 1 oder 2) | belegt | Katalogname `set_scene_overwrite_act` passt nicht; Test 279 |
| 280 | `set_room_variant` | (gebiet, raum, n) | belegt | Test PAK-Variante |
| 113 | `set_door_flags_in_scene` | (gebiet, raum, ausgang, merker) | belegt | überschreibt das Türfeld (`0x500390`), Türregel in `docs/module-gegenstaende.md` |
| 193 | `send_char_to_scene` | (figur, gebiet, raum, n) | vermutet | chains/cells: `char_exit_door(DAVID, 2)`, dann 193(DAVID, winter, palace33, 65539) |
| 44 | `char_exit_door` | (figur, ausgang) | vermutet (Katalog) | Figuren gehen durch einen Ausgang; bei David folgt der Raumwechsel |
| 111 | `get_entry_door` | () | belegt | rain/adesew06 `log_string("entry door num:")` mit der Rückgabe; -1 = Ankunft ohne Tür (rain/cld_rd_3 "map entry from wizard") |
| 7, 216, 77, 124, 191, 192 | Raumgedächtnis | (id, ...) | 7 belegt, Rest vermutet | 7 schreibt drei Werte im eigenen Raum (belegt: verdante/mushring loggt danach "New time:" und `script_time`), 77 in einem anderen (`save_room_memory_in`), 191/192 fragen ab, 216/124 lesen; 77 schreibt Kennungen, die der Zielraum mit 191 abfragt (15 von 16, Erhebung) |
| 203 | `play_movie` | (name) | belegt | 4 Smacker-Filme in silver/intro (Test) |
| 204 | `play_avi` | (name) | belegt | `OUT2.AVI`, `OUTCOMP.AVI` in outro/e_onship, beide Dateien in silver/intro |
| 38 | `end_game` | () | vermutet | einziger Aufruf, in outro/e_onship zwei Schritte nach `OUTCOMP.AVI` |
| 248 | `show_item_received` | (gegenstand, 100 oder 200) | vermutet | folgt sonst auf `add_item_to_char` desselben Gegenstands (rain/rayalley 115, rain/tavern01 74); in haven/h_orout nach `jangive` des Herzogs mit 107 (`map` laut silver-sct `items.md`) ohne `add_item_to_char` davor, danach einmalig 11 |
| 11 | `show_map` | () | vermutet | einziger Aufruf direkt nach 248(107) in haven/h_orout; vermutet schaltet es die Karte frei oder öffnet sie |

Weltkarte (belegt im Test, Deutung vermutet): `levels/map.sct` Skript 0 legt eine Tabelle in `map_locations_p`, 29 Orte zu 9 Wörtern: Zeiger auf Gebiet, Raum, Ankunftsausgang, Zeiger auf den Namen, 0, x und y auf der Karte, 0, 0; Ende -1. Orte: haven h_campbt (REB_CAMP), h_orout (ORACLE), dig; verdante firetree, exbarrac, dockside, outermil, davhouse; monarea monleft; chains bridge, chain; rain wiztower, wizard, adesew02, tavern01, r_bridge, to_dock; gno entrance, screen1, teleroom; spires entrance, window; winter turt, icecave1, cliffsa, palace33; deadgate shipdock, boneyard; atro atro9 (DEADZONE). Laut Handbuch reist man mit der Karte nur zu besuchten Orten; sie erschließt also keine neuen Räume, verkürzt aber Wege und führt einseitige Wege zurück. Die Karte bekommt die Gruppe vermutet in haven/h_orout (248 zeigt Gegenstand 107 an, danach ruft das Skript einmalig 11); ein `add_item_to_char` mit 107 gibt es in keinem Skript. `levels.sct` legt `collected_map_p` an (vermutet: welche Orte besucht sind). Ankunft über die Karte: `get_entry_door()` liefert -1.

Filme: Skripte nennen nur `BOAT2`, `boxrlo`, `eroom3`, `spindown` (203) und `OUT2.AVI`, `OUTCOMP.AVI` (204). `intro.avi`, `info.avi`, `silver2.smk` und `outroa.smk` kommen in keiner `.sct` vor (Suche über alle Dateien): vermutet spielt die Exe sie selbst (Vorspann, Abspann). `gPlayOutro` wird in outro/e_throne nach `spindown` auf 1 und in outro/e_gates auf 0 gesetzt, `outro_active` in palace/nether, outro/e_throne und outro/e_onship auf 1; was die Exe damit tut, ist offen.

## Erreichbarkeit

Raumgraph aus `tests/test_world_graph.cpp`, erweitert im Test `function_survey`: Stufe 1 nur Ausgänge der Haupt-PAK, Stufe 2 dazu Skript-Raumwechsel 230 und 193 (Kante vom Raum des Skripts zum Ziel, ohne Bedingung), Stufe 3 dazu die Ausgänge der Varianten `rep<n>.pak`. Start `verdante/davhouse`.

| Gebiet | Ordner | Ausgänge | + Skript | + Varianten |
|---|---|---|---|---|
| atro | 5 | 0 | 5 | 5 |
| chains | 15 | 0 | 0 | 15 |
| deadgate | 11 | 0 | 10 | 10 |
| gno | 33 | 22 | 31 | 31 |
| haven | 25 | 15 | 15 | 24 |
| lmetalon | 17 | 0 | 16 | 16 |
| monarea | 9 | 7 | 9 | 9 |
| outro | 9 | 0 | 9 | 9 |
| palace | 13 | 0 | 13 | 13 |
| rain | 75 | 57 | 58 | 68 |
| spires | 8 | 0 | 8 | 8 |
| verdante | 30 | 27 | 27 | 27 |
| winter | 30 | 29 | 29 | 29 |
| zusammen | 280 | 157 | 230 | 264 |

Belegt: die 16 übrigen Ordner sind 14 Ordner, die nicht in `levels.sct` stehen (Türflächen können sie nicht nennen: deadgate/boneyrdb, gno/entoute2, gno/screen6a, haven/pathend2, rain/ray_sc, rain/rivertwo, rain/scaledn1, rain/tunlpas2, rain/wizardry, rain/wiztowe2, verdante/docksid3, verdante/docksid4, verdante/exbarra2, winter/cliffsa1), dazu `lmetalon/boarbod2` und `rain/cloud_rd`. Vermutet: Arbeitsstände oder gestrichene Räume. Damit kommt die Engine mit drei Mechanismen durch die ganze Welt: Ausgänge, 230/193 und PAK-Varianten (280, Raumfeld +4).

## Weg in jedes Gebiet

Bedingungen aus den Bedingungsketten der Fundstellen (Raumzustand, Skript, Schritt der Zwischenszene). "Exit" heißt Türfläche, "Variante" Türfläche nur in `rep<n>.pak`.

| Gebiet | Weg hinein | Bedingung, Auslöser | Stand |
|---|---|---|---|
| verdante | Start (davhouse) | siehe Handlung; vermutet beginnt das Spiel in verdante/dockside Zustand 1 | Kante belegt, Start vermutet |
| haven | Exit verdante/barrlink nach haven/havenadd; havenadd Zustand 1 schickt per 230 nach haven/h_torain | havenadd SCRIPT_6 Schritt 20 | belegt (Kanten), Ablauf vermutet |
| gno | Exit haven/h_to_gno nach gno/entouter (und zurück); im Gebiet 230 goingdwn nach boilarea ("David is near lift...", Zustand 1), entouter nach entrance (Zustand 3), gnolast nach entouter | Fahrstuhl und Zwischenszenen | belegt (Kanten) |
| winter | Exit haven/h_sentl, h_setbak nach winter/turt | frei über Ausgänge | belegt |
| monarea | Exit verdante/monkcave, swamp7 nach monarea/location; 230 monkcave nach gallery1 (monkcave Zustand 2) | monkcave SCRIPT_7 Schritt 11 | belegt (Kanten) |
| rain | Exit haven/h_toverd nach rain/rain_loc; 230 haven/h_camptp nach rain/rain_loc (h_camptp Zustand 2, SCRIPT_28, nach dem Gespräch `S_DUKREB`) | h_camptp Zustand 2 setzt gno/teleroom per 230 (Zielzustand 2, nach dem Film `BOAT2`) | belegt (Kanten), Ablauf vermutet |
| chains | Exit rain/jack3 nach chains/bridge; jack3 liegt hinter rain/fld_kngt, das nur die Variante rep1 von rain/cld_rd_3 erreicht (280(rain, cld_rd_3, 1) aus rain/adesew02 SCRIPT_3 Schritt 7) | Variante von cld_rd_3 | belegt (Kanten), Ablauf vermutet |
| deadgate | 230 verdante/dockside nach deadgate/shipdock (SCRIPT_20, Logs "heroes have no money", "go to deadgate", "heroes decline": Überfahrt gegen Geld); Variante rep3 von dockside hat einen Exit nach shipdock (280(verdante, dockside, 3) aus chains/cells) | Überfahrt für 300 Gold (134 `get_party_gold` < 300: "heroes have no money", sonst 272 `set_party_gold` mit Abzug), oder nach der Flucht aus chains/cells | belegt (Kanten), Bedingung vermutet; wer SCRIPT_20 startet, ist offen (kein `execute`) |
| atro | Exit deadgate/boneyard nach atro/atro4; zurück per 230 atro4 nach deadgate/boneyard ("start teleport to DEADGATE", atro4 Zustand 2) | frei über Ausgang | belegt |
| lmetalon | 230 haven/h_camptp nach lmetalon/met_beam (h_camptp Zustand 9, SCRIPT_47 Schritt 20 nach `DVDDUK`/`D_DUKHER` ACT_9; ebenso Zustand 12, SCRIPT_50) | Zustand 9 setzen die 8 Orb-Räume, sobald David alle 8 Orbs hat ("all 8 orbs taken!", Summe aus 66 über die Orbs 0 bis 7) | belegt (Kante, Logtext), Ablauf vermutet |
| palace | 230 rain/wizard nach palace/s_throne (wizard Zustand 1 SCRIPT_6 Schritt 14 und Zustand 2 SCRIPT_10, Log "palace"); 230 rain/adesew02 nach s_throne (Zielzustand 2); Exit lmetalon/blacjohn nach palace/s_gates (Endspiel) | im Turm des Zauberers in Rain; Endspiel über Metalon | belegt (Kanten) |
| spires | 230 palace/s_throne nach spires/entrance (s_throne Zustand 1, SCRIPT_4); 230 rain/wizard nach spires/entrance (Zustand 2, Log "spires"); Variante von rain/wizard hat einen Exit dorthin | Teleport aus dem Thronsaal oder dem Zaubererturm | belegt (Kanten) |
| outro | 230 palace/nether nach outro/e_throne (nether Zustand 1 oder 2, SCRIPT_6 Schritt 13); im Abspann nur noch 230 (e_circl2, e_room_2, e_cori_2, e_stway, e_cori_1, e_gates, e_onship) | s_link setzt s_throne auf 3, s_throne Zustand 3 schickt nach nether ("finished teleporting") | belegt (Kanten) |

## Handlungsablauf (Grobskizze)

Abfolge aus Raumzuständen (278, 230-Zielzuständen), Raumwechseln, Logtexten und Dialognamen; Reihenfolge innerhalb einer Stufe ist oft frei. Alles vermutet, wo nicht anders gesagt; jede Stufe nennt ihre Fundstellen.

1. **Vorspiel in Verdante.** verdante/dockside Zustand 1 legt Fuge (FFUGE, mit `daveswrd`), den Herzog, William, Soldaten und drei Frauen an, ohne David, mit Eingabesystem 2 und Raumanimationen `dockhead`, `dockmob1/2`; am Ende 230 nach verdante/davhouse Zustand 1 (dockside SCRIPT_10 Schritt 31). Daraus vermutet: das Spiel beginnt mit dieser Szene im Hafen (Fuge holt die Frauen), nicht in davhouse. Eine zweite Wiedergabe würde davhouse auf Zustand 1 zurücksetzen. Wo das Original den Startraum festlegt, bleibt offen (kein Skript nennt ihn).
2. **Davids Haus.** davhouse Zustand 1 ("act1"): David (`HDAVID`), Großvater als Übungsgegner, Ausgänge 0 und 1 gesperrt (`door_restriction_p`); beim Verlassen Zustand 2, davinner und davhouse schalten sich gegenseitig weiter (278 davhouse 2, davinner 3). Danach ändern sich Verdante-Räume: dockside Zustand 2 und 3 mit Varianten rep1, rep2, barabott 3, subarch 3.
3. **Haven, Lager der Rebellen.** Über barrlink nach havenadd, 230 nach h_torain. haven/h_campbt Zustand 1 (Szene mit dem Herzog: "finished scroll to Duke") schickt per 230 nach h_camptp Zustand 1 (`DUKDVD`, `DUKREB`). h_camptp ist die Nabe der Handlung mit den Zuständen 1 bis 12 und 15.
4. **Orakel und Karte.** h_campbt Zustand 3 (gesetzt von rain/wiztower per 230) schickt nach haven/h_orout; h_orout und h_oracle wechseln per 230; in h_orout gibt der Herzog die Karte (248 mit 107). Beim Verlassen von h_orout Zustand 1 setzt das Skript davhouse 5, barabott 5, h_torain 4.
5. **Gno.** Bibliothek mit Professor und Wichten; screen6 Zustand 1 baut das Gebiet um (gnolib1, secret, tosecret, Ausgänge von boilarea, entrance, entouter über 113, Herzog per 193 nach boilarea); libarea5 setzt sieben Räume auf Zustand 2 und `is_room_cleared` 2. boilarea Zustand 3 schickt per 230 nach gno/teleroom (Zielzustand 2): Sternwarte, Film `BOAT2`, dann 230 nach haven/h_camptp mit Zustand 2 (teleroom SCRIPT_6).
6. **Rain.** h_camptp Zustand 2 (SCRIPT_28, `S_DUKREB`) schickt per 230 nach rain/rain_loc. In Rain: wiztower (Turm des Othmar, Kartenname OTHS_TOW) Zustand 1 setzt beim Verlassen 20 Räume auf erledigt (279, 1) und schickt per 230 nach haven/h_campbt Zustand 3; tunlpas setzt 10 Räume auf 279-Wert 2; ratunder (Orb Säure), river, rayalley; tavern01; der Fährmann in cld_rd_3 (Dublone, Floß 217, 225, 148) bringt nach rain/wizard (Thadeus, THAD_TOW). wizard Zustand 1 setzt bei Antwort 1 h_camptp auf 5.
7. **Die acht Orbs.** Räume, die nach dem Aufnehmen die Summe der 8 Orbs prüfen und bei 8 h_camptp auf Zustand 9 setzen (dazu 279 0 und 280 1 für h_camptp): atro/atro10 (Licht, `create_item(7)`), haven/dig (Zeit, 6), winter/ice_tomb (Eis, 1), winter/palace34 (Erde, 4), rain/ratunder (Säure, 5), spires/window (Leben, 2), rain/inwiztow und verdante/mill1 (ohne `create_item`, vermutet Feuer und Blitz). Gegenstandsnummern nach silver-sct `items.md`. Die Wege dorthin: Winter frei über Haven; Spires und Palace über den Zaubererturm in Rain; Deadgate per Schiff aus Verdante; Atro über deadgate/boneyard.
8. **Winter und Chains.** winter/icecave4 Zustand 1 setzt h_camptp 4 und gno/entrance 4; winter/palace33 (Thronsaal der Glass) Zustand 3 setzt h_camptp 7 und h_orout 10. Chains (Kerker) über rain/jack3; aus chains/cells führt 193 David nach winter/palace33, zugleich dockside Zustand 4 und Variante rep3 (Weg nach Deadgate). h_camptp Zustand 5 schaltet auf 6, wenn das Raumgedächtnis 12345 in winter/palace33 und spires/window steht (192).
9. **Deadgate und Atro.** Überfahrt aus dockside; deadgate/pitprop setzt h_camptp 8; boneyard setzt haven/pondend Zustand 3 und Variante rep1 ("set haven pondend to act3"); atro/atro4 schickt zurück nach boneyard.
10. **Metalon.** h_camptp Zustand 9 (alle Orbs) oder 12: Gespräch mit dem Herzog (ACT_9), 230 nach lmetalon/met_beam. In Metalon schalten metleft, bloodfal (boarbody 2), black_in und black_3 (Teleporter zwischen beiden per 230, "TELEPORT"), black_3 nach blacjohn; Exit blacjohn nach palace/s_gates.
11. **Silvers Palast und Endkampf.** palace/s_link setzt s_throne auf Zustand 3; s_throne Zustand 3 (SCRIPT_9, "finished teleporting") verwandelt David mit 141 in die Figurenart 12845056 (0xC4 << 16, vermutet Nemesis-David, `chars/nemdave`) und schickt per 230 nach palace/nether. nether SCRIPT_6 setzt ihn mit 141(david, 65536) zurück, setzt `outro_active` 1 und schickt per 230 nach outro/e_throne (nether SCRIPT_4 und SCRIPT_8 verwandeln ebenfalls in 12845056).
12. **Abspann.** outro/e_throne (Gespräche mit den Gefährten, "now it's time for a cut scene", Film `spindown`, `gPlayOutro` 1), dann per Ausgang und 230 durch e_link, e_circl2, e_room_2 (Film `eroom3`), e_cori_2, e_stway, e_cori_1 (Film `boxrlo`), e_gates (`gPlayOutro` 0) nach e_onship: Glass, Herzog, Long John und Nemesis an Bord, `OUT2.AVI`, Gespräch `S_GLADVD`, `OUTCOMP.AVI`, dann 38 (vermutet Spielende).

Kurz: Verdante (Hafen, Haus) → Haven (Rebellenlager, Orakel, Karte) → Gno (Bibliothek, Sternwarte) → Haven → Rain (Türme, Fährmann, Kanalisation) → freie Phase: Winter, Chains, Deadgate und Atro, Spires und Palace über den Zaubererturm, Haven, Monastery; je Gebiet ein Orb → mit 8 Orbs Haven (Herzog) → Metalon → Silvers Palast, Nether → Abspann auf dem Schiff.

## Fahrplan für Meilenstein 8

Reihenfolge nach Wirkung, jeweils mit den Funktionen aus `docs/funktionen.tsv`:

1. Raumfelder vollständig: PAK nach Wort 1 laden (280, Raumfeld +4), `room_state` (278, 130), `is_room_cleared` (279), Raumgedächtnis (7, 216, 77, 124, 191, 192). Ohne PAK-Varianten bleiben chains, 9 Haven- und 10 Rain-Räume unerreichbar.
2. Skript-Raumwechsel 230 mit Lage und Zielzustand (ohne Türankunft, `get_entry_door()` = -1), 193 für einzelne Figuren, 44 Figuren durch Ausgänge.
3. Weltkarte aus `map.sct` mit besuchten Orten, Gegenstand 107, Ankunft über Ausgang aus Spalte 3.
4. Filme 203 (SMK) und 204 (AVI), `MovieActive` solange ein Film läuft; Spielende 38; Vorspann und Abspann aus der Exe (`intro.avi`, `outroa.smk`) selbst anstoßen.
5. Zählfunktionen der Handlung: Orbs (66 mit David und Orbnummer), Gold (134, 272), Gegenstände (174, 176, 175), Gefährten (172), Dialogantworten (109, 219).
6. Start: neues Spiel in verdante/dockside Zustand 1 ausprobieren (Vorspiel), sonst davhouse wie bisher.

## Offene Punkte

- Wo das Original den Startraum setzt und ob dockside Zustand 1 wirklich das Vorspiel ist.
- Wer dockside SCRIPT_20 (Überfahrt nach Deadgate) startet: kein `execute` in der Datei, vermutet über die KI- oder Dialogtabelle des Kapitäns.
- Was die Merker 2 und 16 von 113 an Ausgängen bewirken; Wort 12 bis 14 des Raumsatzes; ob 11 nach der Kartenübergabe wirklich die Karte öffnet.
- Wer h_camptp auf die Zustände 12 und 15 setzt (kein 278 und kein 230 mit diesen Werten gefunden).
- Bedeutung von 193 Argument 4 (65539 = 0x10003 und 3); ob 230 mit Art 2 und 3 anders überblendet (das Argument ist der Zielzustand, eine eigene Überblendart gibt es dann nicht).
- 5 Aufrufe von 278 setzen Zustände ohne eigenen Zweig im Zielraum (gno/boilintr 4, veranda 4, libarea2 3, gnolib1 3, libarea1 4): vermutet legt das den Raum still.
- Die übrigen offenen Funktionen: `docs/funktionen.tsv`, Spalte `beleg`.
