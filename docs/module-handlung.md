# Modul Handlung: Wege durch das Spiel, Raumwechsel aus Skripten, Varianten, Karte, Filme, Spielende (Meilenstein 8)

Stand 02.12.2026, GOG-Fassung 1.23 deutsch (Build 22789). Baut auf der Deutung der Skriptfunktionen auf (`docs/module-funktionen.md`, Tabelle `docs/funktionen.tsv`) und macht die Handlung im Spielkern spielbar: Raumwechsel aus Skripten, Raumzustände anderer Räume, Raumvarianten (`rep<n>.pak`), Raumgedächtnis, Klickflächen, Weltkarte, Filme aus Skripten und das Spielende mit Abspann. Code: `engine/game/story.h/.cpp`, `engine/game/story_api.cpp`, Änderungen in `game_session`, `game_api_impl`, `room`, `savegame`, `shell_flow`; Ansicht `app/game_story.h/.cpp`, `app/game_view.cpp`, `app/game_shell.cpp`. Test `tests/test_story.cpp` (Filter `story`).

"Belegt" heißt: steht im Test oder ist an den Spieldaten geprüft (Zahlen genannt). "Vermutet" heißt: Deutung aus den Skripten ohne Gegenprobe am Original (das Original wurde nicht gestartet). "Offen" heißt: unbekannt, die Engine trifft eine benannte Annahme.

## Quellen

- Spieldaten: Raumskripte, `levels/levels.sct`, `levels/map.sct`, Raumarchive mit Varianten, `silver/intro`.
- silver-reversing-sct (nadavshemesh, ohne Lizenz, nur gelesen): Übersetzungen `out/*.tsct` (dockside, davhouse, teleroom, wizard, atro4, nether, cells, e_onship, exbarrac, veranda, cld_rd_3, palace33) zum Verstehen der Abläufe. Nichts übernommen.
- Handbuch `manual.pdf`: S. 3 (Einleitung), S. 12 (Karte: "a map of Jarrah is given to the heroes ... brought up by pressing the M key. Once found, the map can be used to travel between locations you have already visited").

## Spielstart

Umgesetzt: Neues Spiel beginnt mit dem Vorspiel in `verdante/dockside` Zustand 1, ohne David; danach führt 230 nach `verdante/davhouse` Zustand 1 (act1), wo `create_char("HDAVID")` David anlegt und der Übungskampf mit dem Großvater beginnt. `GameSession::kNewGameRoom` ist `verdante/dockside`, `kHomeRoom` `verdante/davhouse`.

Begründung (vermutet, aus der Skriptlogik):

- dockside Zustand 1 legt Fuge, den Herzog, William, sechs Soldaten und drei Frauen an, aber keinen Helden (kein `HDAVID`, kein `get_char_handle(65536)` im Zweig), schaltet das Eingabesystem auf 2 und spielt das Gespräch `fugcrowd`; am Ende (Schritt 31) `change_scene("verdante", "davhouse", ..., 1)`.
- Den Zustand von dockside ändert sonst nur dockside selbst (on_exit: 1 wird 2 mit Variante rep1) und `chains/cells` (4, später in der Handlung). Begänne das Spiel in davhouse, liefe beim ersten Besuch im Hafen eine Szene ohne David und würfe ihn zurück in den Übungskampf von act1. Das passt nur, wenn die Szene vor davhouse läuft.
- Wo das Original den Startraum festlegt, ist offen (kein Skript nennt ihn).

Belegt im Test `story_prologue`: das Vorspiel läuft ohne Eingriff durch (Gespräch, Soldaten, 1.740 Takte), endet in davhouse act1 mit David als primärem Helden, Ausgänge 0 und 1 gesperrt, Großvater angelegt; dockside steht danach auf Zustand 2, Variante 1. Der Übungskampf beginnt also weiter in davhouse.

Dazu nötig (Änderung in `create_char`): legt ein Skript David an, solange es noch keinen gibt, wird er David und primärer Held.

## Raumvarianten

Raumfeld +4 (Wort 1 des Raumsatzes in levels.sct) wählt das Raumarchiv: 0 `<raum>.pak`, n `rep<n>.pak` (`GameData::room_variant_pak`, `load_room(..., variant)`, `Room::variant`, `Room::pak_path`). Der Kern liest das Feld beim Betreten; 280 und die Zuweisungen eines Raums an sein eigenes Feld (dockside on_exit `*scene_info_p+1 = 1`) wirken also beim nächsten Betreten (vermutet; die eigenen Zuweisungen stehen in on_exit). Die Darstellung lädt dasselbe Archiv (`Room::pak_path`).

Belegt (`story_variants`): alle 30 Varianten der 26 Räume laden ihr `rep<n>.pak`; `rain/cld_rd_3` hat den Ausgang nach `rain/fld_kngt` (Weg nach chains) nur in rep1; ein Raum mit Raumfeld +4 = 1 wird im Spiel als rep1 betreten.

## Skriptfunktionen

| Nr | Name | Umsetzung | Stand |
|---|---|---|---|
| 230 | change_scene(gebiet, raum, &lage, zielzustand) | Raumwechsel am Ende des Takts (geht einem Ausgang im selben Takt vor); Zielzustand wird nach on_exit des alten Raums gesetzt; Gruppe an die Lage (auf den Boden gelegt), Gefährten versetzt; Ankunft ohne Tür | belegt (Deutung), Reihenfolge Zustand/on_exit vermutet (einziger Fall black_in setzt denselben Wert) |
| 193 | send_char_to_scene(figur, gebiet, raum, n) | Held unterwegs zu einem Ausgang (44): nach dem Ausgang in diesen Raum; sonst am Ende des Takts. Andere Figuren verlassen nur den Raum. n wird nicht gedeutet, Ankunft ohne Tür | vermutet; n offen (das untere Wort 3 ist weder in palace33 noch in boilarea ein Ausgang) |
| 44 | char_exit_door | wie bisher (Figur geht zum Ausgang); wird mit 193 umgelenkt | vermutet |
| 111 | get_entry_door() | Ausgang der Ankunft; -1 nach 230, 193, Karte, Werkzeug | belegt (Deutung) |
| 278, 130 | set_room_state, get_room_state | Raumfeld +8 eines anderen Raums | 278 belegt, 130 vermutet |
| 279 | set_room_cleared | Raumfeld +44 eines anderen Raums (bisher nur protokolliert) | belegt |
| 280 | set_room_variant | Raumfeld +4 eines anderen Raums, wirkt beim Betreten | belegt |
| 113 | set_door_flags_in_scene | schreibt das Türfeld des Raums (`engine/game/doors.cpp`) | belegt (0x500390) |
| 7, 216 | save/load_room_memory | Satz {id, a, b, c} im laufenden Raum; 216 schreibt alle vier Wörter (vorher fälschlich a, b, c ab Wort 0) | vermutet, gestützt: exbarrac liest nach `216(333, &VAR_59)` den Wert aus VAR_60, veranda nach `216(0, &VAR_40)` die Lage aus VAR_41 bis 43 |
| 77, 124, 191, 192 | Raumgedächtnis anderer Räume | 77 schreibt Satz in Raum X, 124 liest, 191/192 fragen ab | vermutet |
| 203, 204 | play_movie, play_avi | `intro/<name>.smk` bzw. `intro/<name>`; MovieSink meldet; Logik steht bis `finish_movie()`; Spielvariable MovieActive 1 währenddessen | belegt (Namen), Stillstand vermutet (e_cori_1, e_room_2, e_throne warten auf `!MovieActive`; e_onship wartet einen Takt) |
| 38 | end_game() | Ende über MovieSink, danach kein Takt und kein Speichern; Exe: Abspann-Bildschirm (`0x49b5f0`) | belegt |
| 11 | show_map() | Karte frei, Ansicht öffnet sie | vermutet |
| 248 | show_item_received | mit 107 (map) gilt die Karte als erhalten; Anzeige an die Gegenstände | vermutet |
| 22 | is_char_handle_in_level | liefert jetzt die Figur statt 1 (palace33 nimmt die Rückgabe als DAVID) | belegt (`docs/funktionen.tsv`) |
| 171 | get_hero_near_pos | liefert jetzt die Figur statt 1 (atro4 gibt sie an 250 weiter) | vermutet |

## Klickflächen (global_zone_type)

Belegt (`story_zones`): Flächen mit Flag-Low-Byte 4 tragen in Byte 1 eine Art; alle 9 Räume, deren Skript `global_zone_type` mit einer Zahl vergleicht (chains/arches, gno/teleroom, lmetalon/black_in, bloodfal, kinghd_3, palace/s_room_2, rain/adesew02, towngate, wizard), haben eine Fläche dieser Art (18 in allen gefundenen), gno/boilarea hat keine. Vermutet: ein Klick darauf setzt `global_zone_type` (das Skript setzt es danach selbst auf 0, teleroom läuft dann zum Sitz; wizard wertet es neben `CLICKED_DOOR` aus). Umsetzung: `RoomZone` in `Room::zones`, `zone_at`, `Story::click_zone`; die Ansicht prüft jeden Linksklick vor dem Eingabeschema (der Klick geht danach normal weiter). Ohne die Klickflächen kamen teleroom (BOAT2, nach Haven), der Zaubererturm (nach Palace und Spires) und Metalon (black_in, bloodfal) nicht weiter.

## Raumanimationen mit Steuerwort

Viertes Argument von 160 `play_2d_anim` ist ein Satz im Datenabschnitt; Wort 0 steuert (vermutet aus gno/teleroom: `play_2d_anim("teleseat", 0, 1, &VAR_9)` mit VAR_9 = {0, 0, 0}, später `VAR_9 = 1` und Warten auf `VAR_9 == -1`; 28 Dateien warten auf `== -1`): 0 hält auf dem laufenden Bild an (von Anfang an: dem ersten; auch mitten im Ablauf, belegt `0x506f10`, palace/s_room_2 hält so auf Bild 2), 1 spielt, die Logik schreibt -1, wenn eine Animation ohne Wiederholung zu Ende ist (`RoomAnim::flag_ptr`, `paused`, `GameSession::update_room_anim_flags`). dockside übergibt {1, 0, 0}, spielt also sofort. Belegt an der Exe (`0x506f10`): Wort 1 ist die laufende Bildnummer (s_throne wartet auf Bild 49 von blood_a), und nur Bit 0 des zweiten Arguments wiederholt (`throne` mit 0x80000000 läuft einmal; das Bit unterdrückt im Original zusätzlich das erste Bild beim Warten, hier nicht nachgebaut). Das Bit 0x40000000 hält die Animation an; Skripte setzen und löschen es über `smack_object_p` + 2.

## Filme und Spielende im Ablauf

- `MovieSink` (game/sinks.h): `play_movie(rel)`, `game_completed()`. Die Logik steht während eines Films (`Story::waiting`, kein Takt, deterministisch).
- Spielablauf: `ShellFlow::play_game_movie` geht in den Zustand Film, Esc oder Klick überspringt, danach zurück ins Spiel mit dem Auftrag `GameMovieDone` (die Ansicht ruft `finish_movie()`). `end_game` führt zu `ShellFlow::game_completed()`: Spiel beendet, Abspann-Bildschirm, Hauptmenü (`docs/module-ablauf.md`, Test `story_shell`).
- `-game` läuft durch dieselbe Schleife; nach dem Abspann endet das Programm.
- AVI: `VideoView` nimmt die gewandelte Fassung (`docs/module-video.md`).

Belegt (`story_movies_end`): outro/e_onship Zustand 1 meldet `intro/out2.avi`, 20 Takte ohne Wirkung (gleicher Zustand, MovieActive 1), danach `intro/outcomp.avi` und `end_game`; danach kein Takt, kein Speichern. Die Figuren in e_onship erreichen ihre Plätze über Befehlslisten (277, unten); der Test `story_movies_end` braucht kein Werkzeug mehr, `story_final_battles` erreicht `end_game` ebenso.

## Weltkarte

- Orte aus `levels/map.sct` (`load_map_places`): belegt (`story_map`), dass Wort 2 bei allen 29 Orten ein Ausgang mit Türsatz im Raum ist; die Gruppe kommt dort an (Türsatz B, geht nach C), `get_entry_door()` liefert -1 (vermutet: Ankunft ohne Tür; rain/cld_rd_3 behandelt -1 als Ankunft ohne Steg).
- Freigabe: 11 (`show_map`) oder 248 mit 107; Werkzeug `map`. Besucht ist ein Ort, wenn die Gruppe seinen Raum betreten hat (`Story::visited`, gespeichert).
- Reise (`GameSession::travel`): nur mit Karte, zu besuchten Orten, nicht im Dialog, nicht in Zwischensequenzen (Eingabesystem 2), nicht während Film oder anstehendem Raumwechsel; wechselt sofort zwischen zwei Takten.
- Ansicht (`GameMapOverlay`, `ui::WorldMap`): Taste M (Handbuch S. 12) oder 11 öffnet, nur besuchte Orte, Linksklick reist, M, Esc oder rechte Taste schließt; solange sie offen ist, läuft kein Takt.

## Spielstand (Version 6)

Neu in `engine/game/savegame.cpp` (Version 6, weil Version 5 im Kampf-Baustein vergeben ist; beim Zusammenführen kommen beide in eine Folge): Variante des geladenen Raums, Raumgedächtnis als drei Ganzzahlen (bis Version 5 als Lage gelesen und gerundet), Steuerwort und Wartezustand der Raumanimationen, Handlung (`Story::write_state`: Eingangstür, besuchte Räume, Karte, Spielende, Türmerker, 193 unterwegs). Ältere Stände laden mit Variante 0 (so lud der Kern sie bisher). Nicht speicherbar: während eines Films, nach dem Ende, mit anstehendem Raumwechsel. Belegt (`story_savegame`): Stand in rain/cld_rd_3 Variante 1 mit Raumzustand, Karte und besuchten Räumen lädt in eine fremde Session mit gleichem `state_hash` und Byte für Byte gleichem Zustand, 300 Takte danach weiter gleich.

## Werkzeuge

```
silver.exe -data <spiel> -game gebiet/raum -state n          Raumzustand vor dem Betreten
silver.exe ... -game ... -input "goto,gebiet/raum,n;var,wort,wert;map;exit,n;walk,x,y,z;clickzone,18;key,m;..."
silver.exe ... -shell -input "...;goto,gebiet/raum,n;var,wort,wert;map;..."
```

- `goto,gebiet/raum[,zustand]` (`GameSession::debug_goto`): Gruppe sofort dorthin, Raumzustand vorher setzen, Ankunft ohne Tür.
- `var,wort,wert` (`debug_set_script_var`): Datenwort des laufenden Raumskripts, für Zwischensequenzen, die auf noch fehlende Teile warten (Befehlslisten 277, Kampf). Achtung: die Namen `VAR_n` in silver-sct sind nur am Anfang des Datenabschnitts Wortnummern (e_onship VAR_5 bis VAR_9 und nether VAR_0 geprüft), danach nicht.
- `map` gibt die Karte. `exit,n` oder `exit,gebiet[/raum]` schickt den primären Helden durch Ausgang n bzw. den ersten mit diesem Ziel; `walk,x,y,z` lässt ihn zu einem Raumpunkt laufen; `clickzone,art` klickt mit der Maus auf die Bildmitte der Klickfläche dieser Art (echter Klick über die Ansicht).
- Im Protokoll stehen beim Betreten jetzt auch die Klickflächen mit Lage im Bild (zum Klicken in Eingabeskripten).

## Test `story`

| Fall | Ergebnis |
|---|---|
| story_prologue | siehe Spielstart |
| story_variants | 30 Varianten, Ausgang nur in rep1, Betreten mit Variante |
| story_zones | 9 von 9 Räumen |
| story_reach | Raumlader des Kerns: Ausgänge aller Varianten plus 230 und 193; vom Vorspiel erreichbar 264 von 266 Räumen aus levels.sct, unerreichbar nur lmetalon/boarbod2 und rain/cloud_rd (wie in `docs/module-funktionen.md`) |
| story_probes | je Gebiet ein Übergang, siehe unten |
| story_send_char | 193 lenkt einen Helden auf dem Weg zum Ausgang nach winter/palace33 um |
| story_movies_end | Filme, Stillstand, Spielende |
| story_map | Karte, Reise |
| story_savegame | Spielstand exakt |
| story_shell | Ablauf mit Skriptfilm und Abspann-Bildschirm |
| story_final_battles | palace/s_throne bis zum Abspann ohne Werkzeug (`docs/module-kampf.md`, Endkämpfe) |
| story_boss_dragade | spires/window: nach dem Auftritt führt der Spieler wieder |

## Wege durch die Handlung (Probe-Übergänge, Test `story_probes`)

Je Gebiet ein Raum im passenden Zustand (`start_in(raum, -1, zustand)`), der Testspieler blättert Dialoge, beantwortet Fragen mit Ja, lässt Filme durchlaufen; wo nötig klickt er die Klickflächen oder geht. Belegt, dass der Kern dabei ins Zielgebiet wechselt:

| Gebiet | Raum, Zustand | Auslöser | Takte |
|---|---|---|---|
| verdante | monarea/gallery2, 1 | 230 nach verdante/monkcave | 1 |
| haven | gno/teleroom, 2 | Klickfläche 18, Sitz (Raumanimation mit Steuerwort), Film BOAT2, 230 nach haven/h_camptp | 902 |
| rain | haven/h_camptp, 2 | Gespräch S_DUKREB, 230 nach rain/rain_loc | 871 |
| lmetalon | haven/h_camptp, 9 | Gespräch ACT_9 (alle 8 Kugeln), 230 nach lmetalon/met_beam | 1.584 |
| palace | rain/wizard, 2 | Klickfläche 18, Floß, 230 nach palace/s_throne | 363 |
| spires | palace/s_throne, 1 | 230 nach spires/entrance | 1.141 |
| deadgate | atro/atro4, 2 | Held geht zum Teleporter (171 im Radius 200), 230 nach deadgate/boneyard | 325 |
| outro | palace/nether, 1 | Kampf gegen Apocalypse per Werkzeug als gewonnen (VAR_0 = 11, Gegner entfernt), 230 nach outro/e_throne | 669 |
| winter, gno, atro, chains, monarea | haven/h_sentl, haven/h_to_gno, deadgate/boneyard, rain/jack3, verdante/monkcave | Ausgang (in diese Gebiete führt außer 193 nach palace33 kein Skript-Raumwechsel aus einem anderen Gebiet); der Test läuft ohne Gegenstände, im Spiel braucht der Ausgang nach Atro den Knochenschlüssel | 39 bis 243 |

Dazu: Vorspiel dockside nach davhouse (`story_prologue`), Zaubererturm rain/wiztower Zustand 1 nach haven/h_campbt und h_campbt Zustand 3 nach haven/h_orout (Erkundung).

## Was spielbar ist

- Vom neuen Spiel an: Vorspiel, davhouse act1 mit Übungskampf, alle Ausgänge, alle Skript-Raumwechsel mit Zielzustand, Varianten, Raumgedächtnis, Filme mit Rückkehr ins Spiel, Karte mit Reise, Spielende mit Abspann und Hauptmenü, Speichern und Laden dazwischen.
- Erreichbar sind alle Räume außer den beiden ohne Weg (Graph); als Abläufe geprüft sind die Übergänge der Tabelle oben und e_onship bis zum Ende.

## Offen

- Startraum im Original (Begründung oben, nicht beobachtet); was vor dem Vorspiel läuft (Intro im Ablauf).
- Wer dockside SCRIPT_20 (Überfahrt nach Deadgate für 300 Gold) startet; 193 Argument 4; Merker 2 und 16 von 113; ob 11 die Karte öffnet oder nur freischaltet; ob die Karte den Gegenstand 107 im Rucksack verlangt.
- Klick oder Betreten der Klickfläche (heute Klick); weitere Arten als 18 (19 bis 21 werden verglichen, kommen in den Räumen aber nicht vor).
- Steuerwort der Raumanimationen: Bedeutung von Wort 2 des Satzes und des dritten Arguments.
- Chronist und Speichern nur beim Chronisten (Ablauf), Händler, Zählfunktionen der Handlung (Gold 134/272, Gefährten 172) sind nicht Teil dieses Bausteins.

## Bildbelege

Im Bilderordner der Karte (BMP und PNG), Präfix `handlung-`, Entwicklungsrechner, 640 x 480, alle mit `-input` erzeugt und angesehen:

| Datei | Inhalt, Weg |
|---|---|
| `handlung-start-dockside`, `-dockside-gespraech` | neues Spiel (`-game` ohne Raum): Vorspiel im Hafen ohne David, Fuge, Soldaten, Menge, ohne Porträt im HUD |
| `handlung-start-davhouse`, `-davhouse-uebung` | dasselbe Spiel nach 230 aus dem Vorspiel (Takt 1.918): David vor dem Haus, Großvater: "Jetzt gehe ins Haus, und hole dein Schwert." |
| `handlung-deadgate-boneyard` | atro/atro4 Zustand 2, David geht zum Teleporter, 230 nach deadgate/boneyard (Takt 326) |
| `handlung-atro-atro4` | deadgate/boneyard, Klick auf den Ausgang nach Atro (mit dem Knochenschlüssel aufgeschlossen, `door_key.sct`), Ankunft in atro/atro4 |
| `handlung-chains-bridge` | rain/jack3, Ausgang nach chains/bridge |
| `handlung-lmetalon-gefaehrtenwahl`, `-met_beam` | haven/h_camptp Zustand 9: Gespräch ACT_9, Gefährtenwahl bestätigt, 230 nach lmetalon/met_beam (Takt 1.953) |
| `handlung-palace-s_throne`, `handlung-spires-entrance` | rain/wizard Zustand 2: Klick auf die Klickfläche 18, Floß, 230 nach palace/s_throne (Takt 363, Gespräch dort), 230 weiter nach spires/entrance (Takt 1.849) |
| `handlung-outro-e_throne` | palace/nether Zustand 1, Kampf per Werkzeug übersprungen (`var,0,12`), 230 nach outro/e_throne (Takt 315) |
| `handlung-karte`, `handlung-karte-reise-turt` | Weltkarte mit Taste M (nur besuchte Orte; "Turm" am unteren Rand), Klick auf Turm, Ankunft in winter/turt am Ausgang 0 |
| `handlung-film-boat2-vorher-sitz`, `handlung-film-boat2` | gno/teleroom Zustand 2: Klick auf die Klickfläche (Sitz), David am Fernrohr, Skriptfilm BOAT2 |
| `handlung-ende-film-out2`, `-e_onship-gespraech`, `-film-outcomp`, `-abspann-outroa`, `-hauptmenue` | Spielablauf (`-shell`): Neues Spiel, `goto,outro/e_onship,1`, `var,9,1;var,8,1`; OUT2.AVI (gewandelt), Gespräch S_GLADVD, OUTCOMP.AVI, end_game, Abspann outroa.smk, Hauptmenü (Protokoll: Takt 875 Spielende) |

Bemerkungen zu den Läufen: Zeilen ohne Sprache brauchen einen Klick oder die Leertaste (wie im Test der Testspieler); die Gefährtenwahl in h_camptp braucht den Haken. Leertaste überspringt auch Filme.

## Überfahrt nach Deadgate (Karte 3295)

dockside Zustand 5: der Kapitän wartet, ein Klick startet `DVDCAP:ACT_4` mit der Frage `?CAPHERA`; SCRIPT_20 wertet die Antwort aus (`get_party_gold` kleiner als 300: `C_HERNOM`, bleibt; sonst `C_HERYES`, 300 Gold weniger, `change_scene` nach deadgate/shipdock). Belegt: Test `items_ferry_to_deadgate` (ohne Gold keine Überfahrt, mit 300 Gold fährt die Gruppe und zahlt). Wie SCRIPT_20 startet, ist an der Original-Exe geklärt: der Bytecode von `_infinite_loop` springt in room_state 4 und 5 auf `execute SCRIPT_20`; die Lesefassung silver-sct (`out/dockside.tsct`) lässt Fälle mit geteiltem Sprungziel aus, ihre Falllisten sind unzuverlässig (20 Switches in den Raumdateien betroffen). Die Exe kennt keinen anderen Startweg für Skripte (`FUN_004cec70` ruft nur Skript 0, 1, 2 des Raums, alle übrigen kommen per `execute` im Bytecode). Zuvor fehlten `get_party_gold` (134) und `set_party_gold` (272) im Gegenstände-Baustein, darum blieb die Überfahrt hängen.

## Befehlslisten der Figuren (Karten 3292, 3500)

`play_char_ai_script` (263) und `run_char_command_script` (277) bekommen eine Liste aus Datenwörtern des Raumskripts. Umgesetzt in `engine/game/char_script.*` (`CharScripts`), alle Opcodes samt Bedeutung stehen im Kopf von `char_script.h`. Belegt an der Original-Exe (GOG 1.23): Interpreter `0x467ea0`, Opcodetabelle `0x6b89f8` mit je `{Start, Abfrage, Operandenzahl}`, Funktionstabelle ab `0x6bd3c8` (263 = `0x468540`, 277 = `0x468580`). Test `charscript_lists`: von 323 Aufrufen in allen Skripten haben 321 eine feste Adresse (2 eine berechnete), jede dieser Listen besteht nur aus bekannten Opcodes und endet mit 8.

- Anweisung: `[Opcode][Operanden]`, jede braucht mindestens zwei Takte (Start, dann Abfrage je Takt). Eine neue Liste verbringt davor einen Takt mit dem Anfang.
- 277 beginnt von vorn. 263 tauscht nur die Liste; sie gilt ab dem nächsten Opcode 7 oder, wenn die Figur noch keine hatte, sofort. Keine von beiden schaltet die KI ein.
- Der Interpreter ist Modul 13 von 14 Verhaltensmodulen je Figur (Tabelle `0x6b64b0`). 70 und 71 schalten Module aus (eines oder eine Maske), 79 und 80 an, 72 alle aus, 1 und 2 aus und wieder an; die Opcodes 24 und 25 sind 80 und 71. Hier wirken zwei Module: 0 (Ziele wahrnehmen, `0x468620`) als KI der Figur und 13 als "Liste läuft".
- rain/tavpass: 70 nimmt den beiden Raufbolden Modul 0, ihre Listen spielen die Schlägerei vor, setzen die Merker, auf die das Raumskript wartet, und schalten die KI mit 24 am Ende ein. Vorher blieb die Szene stehen, weil 263 die KI sofort einschaltete, Opcode 4 (warten) übersprungen wurde und die Gefährten in der Zwischenszene weiterkämpften.
- Zwischenszene und Dialog (Eingabesystem 2 und 4): auch die Gefährten kämpfen nicht (`0x45fe60`, `0x456e60`).
- Die Liste ruht bei toten und kämpfenden Figuren und während der Spieler mit der Figur spricht.
- Gespräch zwischen zwei Figuren (9): der Angesprochene geht hin, beide drehen sich zueinander, der eine macht eine Geste aus der Liste bei `0x6b89a8`, danach laufen beide Listen weiter (die Antwort des anderen kommt nur, wenn er schnell genug ist; so steht es im Code der Exe).
- Spielstand Version 14 speichert Liste, Anweisung, Zustand, Zähler, Gesprächspartner und Wegziel; ältere bleiben lesbar.
- Test `story_movies_end` läuft ohne Werkzeug: bei zwei Gefährten wartet die Liste des ersten auf Wort 5, das SCRIPT_7 auf 0 setzt, das Zeichen an David gibt die des zweiten.
- Eigene Wahl: findet die Wegsuche keinen Weg, wird die Anweisung übersprungen (die Exe versucht es weiter). Abstände im Gespräch sind vermutet. 12 läuft in der Exe über `0x4a17a0` (Funktion 226, noch nicht gebaut) und hier angenähert als Angriff mit diesem Code in Blickrichtung (13). 27 (Sprung) spielt nur die Animation, ohne die Figur zu versetzen; 34 (Figurenton) und 37 (aufheben) rufen Funktionen, die noch fehlen (149, 202).
- Spielstand Version 9 speichert die mit 51 gemerkten Gefährten (zwischen palace/s_throne und outro/e_throne). Dieselbe Liste führt die Gefährten, die im Rebellenlager warten (Version 10, docs/module-dialoge.md). Geprüft in `story_savegame`.
- Zurückgeholte Gefährten behalten ihre Werte (Karte 3479, Spielstand Version 12, `game/char_history.*`). Belegt: 51 (`0x4cc9e0`) und der Gang ins Lager (`0x4cbc90`) schreiben die Figur in die Figurengeschichte (`0x4cbe00`: Stufe, Lebens- und Magiepunkte, ausgerüstete Plätze), 221 (`0x4cd4f0`) legt sie daraus wieder an (`0x4cd090`). Umsetzung: alle Werte aus `character_stats_p`, Lebens- und Magiepunkte samt Höchstwert und die Kugel. Abweichung: die Exe sichert aus den Werten nur Stufe, Lebens- und Magiepunkte und rechnet den Rest vermutlich aus der Stufe neu (`0x48bea0`). Der Rucksack hängt am Heldennamen und blieb schon vorher erhalten (im Original ist er vermutlich der gemeinsame der Gruppe). Test `items_companion_keeps_stats`.
- Dazu: `get_david_char` (112) beginnt jetzt die Aufzählung der Gruppe und `get_next_char_from_list` (126) liefert die Gefährten (vorher nur David; outro/e_onship SCRIPT_7 und viele Schleifen über die Gruppe sahen so nur David).
