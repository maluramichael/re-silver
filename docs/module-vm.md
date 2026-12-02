# Modul VM: Skript-Interpreter für die Raumskripte

Stand 02.12.2026, geprüft an der GOG-Fassung 1.23 deutsch (Build 22789). Code: `engine/script/` (`vm`, `game_api`, `functions`, `game_vars`, `null_api`), Test: `tests/test_vm.cpp` (Filter `vm_`), Protokoll in silver.exe: `-script-trace gebiet/raum` (`app/script_trace.cpp`). Der Leser der Dateien ist `engine/assets/script` (`docs/module-script.md`).

"Belegt" heißt: an allen 461 Dateien geprüft, steht im Test. "Vermutet" heißt: Deutung ohne Gegenprobe am Original. "Offen" heißt: unbekannt, die VM trifft eine benannte Annahme.

## Quellen

silver-reversing-sct von nadavshemesh (Stand `b4a1a8d`, ohne Lizenz, nur gelesen): `docs/sct/code.md` und `format.md` (Semantik der Anweisungen, Ablauf der Skripte 0, 1, 2), `docs/catalog/functions.md` und `func_refs/*.md` (Namen und Fundstellen der Funktionen), `docs/catalog/gamevars.md` und `sct/game/gamevar.c` (Spielvariablen), die Übersetzungen `out/*.tsct` zum Verständnis. Nichts davon ist übernommen oder ausgeführt. Die übrigen Kataloge (`items.md`, `enemies.md`, `characters.md`, `levels.md`, `sound.md`, `3d_fx.md`) beschreiben Werte der Argumente (Gegenstands-, Gegner-, Tonnummern); sie werden erst gebraucht, wenn die Engine die Funktionen nachbaut. `docs/console/console.md` beschreibt nur eine gepatchte Original-Exe mit Konsole für `log_string` (205) und `log_var` (206), das ist hier nicht verwendet.

## Schnittstelle für andere Bausteine

| Datei | Inhalt |
|---|---|
| `engine/script/vm.h` | `ScriptVm(GameApi&, GameVars&)`: `load(ScriptFile, "gebiet/raum", "gebiet")`, `enter()` (Skript 0), `tick(schritt = 1)` (Skript 1 oder angehaltener Lauf), `leave()` (Skript 2), `run(n)` (beliebiges Skript, etwa Figurenskripte). Für Funktionen: `read_string(adr)`, `read_word(adr, i)`, `write_word`, `data_var`, `describe(wert)`, `request_wait()`, `vars()`. Statistik `stats()`, Rückruf `set_trace()` |
| `engine/script/game_api.h` | `GameApi`: je Funktion 0 bis 312 eine virtuelle Methode mit Katalogname (`char_walk_to(char_ptr, x, y, z)`) oder `fn_<nr>`, nach Gruppen geordnet; ohne Überschreibung geht der Aufruf an `unhandled(nr, args, argc)`. `call_game_function()` verteilt nach Nummer. Während eines Aufrufs liefert `vm()` die laufende VM |
| `engine/script/functions.h` | `function_info(nr)`: Name, Argumentzahl (Dateien), Argumentzahl (Katalog), Rückgabe genutzt, Quelle, Gruppe, Parametertext; `find_function(name)` |
| `engine/script/game_vars.h` | `GameVars`: globale Variablen (`global(b)`), Objektfelder (`object_field(objekt, zeiger, versatz)`), Raumfelder (`scene_field(raum, versatz)`: `room_state` 8, `is_room_cleared` 44), Namen (`game_var_label`) |
| `engine/script/null_api.h` | `NullApi`: zählt und protokolliert, liefert Standardwerte (Liste im Header) |

Einbau in die Engine (vermutet, so gedacht): beim Betreten eines Raums `parse_script` der Datei `levels/<gebiet>/<raum>/<raum>.sct`, `load`, `enter`; je Spieltakt `tick`; beim Verlassen `leave`. Die Engine leitet von `GameApi` ab und überschreibt nach und nach die Methoden, die sie kann; der Rest bleibt bei `unhandled`. `GameVars` lebt über den ganzen Spielstand (Raumzustände, Figurenwerte).

## Werte und Daten

- Alle Werte sind 32-Bit-Zahlen mit Überlauf (vermutet wie im Original auf x86). Division und Rest durch 0 ergeben 0 und werden gezählt (offen, was das Original tut). Rest wie in C (`-7 % 3 = -1`, vermutet).
- Adressen im Datenabschnitt sind Byteadressen ab `ScriptVm::kDataBase` (frei gewählt). Belegt, dass Skripte mit Adressen in Bytes rechnen: `func_ec(int 1, int 0, int 23, var &init_position + int 36)` in silver-sct `func_refs/236.md`, also 9 Wörter weiter. Feldzugriffe `0 5 d [i]` zählen dagegen in Wörtern (vermutet nach silver-sct `code.md`: "arr[4]" ist das fünfte Element).
- Verweise 0xc0 (Datenwörter, die eine Datenwortnummer tragen) werden beim Laden in Adressen umgerechnet (eigener Befund aus `docs/module-script.md`, im Test an `albert.sct`: `override_movement_anims_table` zeigt über zwei Zeiger auf `cough`).
- Die Daten werden bei jedem `load` frisch aus der Datei kopiert, Datenvariablen gelten also je Raumbesuch (vermutet; dafür spricht, dass es eigene Funktionen zum Merken gibt: `save_pos_to_room_memory` 7, `load_pos_from_room_memory` 216).
- Hinter den Daten legt die VM die Namen von Gebiet und Raum ab; `CURRENT_LEVEL` und `CURRENT_SCENE` zeigen darauf (vermutet: Skripte geben sie wie Zeichenketten weiter, `func_bf(int 0, gamevar CURRENT_LEVEL, gamevar CURRENT_SCENE)` neben `func_c0(int 101, "gno", "boilintr")`).
- Funktionsverweise `0 8 f x` (nur `havenadd.sct`, Argument von Funktion 207) werden zu `kFuncRefBase + f`; was 207 damit tut, ist offen.

## Spielvariablen

Belegt (Test `vm_function_table`, alle Dateien): Art 2 hat immer `a = 0` und `b` von 0 bis 101; Art 4 hat die Zeiger 2, 3, 4, 5, 6, 7, 9, 11, 12 und Versätze in ganzen Wörtern.

- Art 2 `b` ist die Katalognummer minus 1 (gamevar.c führt `b` als dritten Versatz). Gegenprobe über die Zahl der Vorkommen je `b` in allen Dateien gegen die Katalogzahlen: `script_time` (b 91) 583 zu 581, `script_object` (37) 803 zu 770, `chronicler_variation` (83) 426 zu 426, `SMACKER_X/Y` (22, 23) je 319 zu 318, `control_char_p` (68) 206 zu 207. `b = 101` fehlt im Katalog (in silver-sct `unknown_02_00_65`, nur `cld_rd_3` und `wizard`, wird nach dem Anlegen des Floßes auf 1 gesetzt).
- Art 4 gehört zu einem Objekt. Vermutet aus den Übersetzungen: Zeiger außer 8 und 9 beziehen sich auf das Objekt in `script_object` (Skripte setzen `gamevar script_object = var X` unmittelbar vor `*smack_object_p+2` oder `*psys_p+1`, Figurenskripte wie `albert.sct` setzen Werte ihrer Figur), Zeiger 9 (`scene_info_p`) auf den laufenden Raum (`room_state` +8, `is_room_cleared` +44; gamevar.c: "saved after leaving room"), Zeiger 8 (`level_info_p`) auf das Gebiet (kommt nicht vor). Zeiger 2 ist unbenannt.
- `script_time` (b 91) setzt die VM beim Betreten auf 0 und zählt je Takt um den Schritt von `tick()` hoch; beim Verlassen wieder 0 (gamevar.c beschreibt die gleiche Lage als `room_timer`: "time elapsed since entrance, reset when leaving room"). Die Einheit ist offen (vermutet ein Spieltakt).

## Ablauf und Warten

- Skript 0 beim Betreten, Skript 1 in jedem Takt, Skript 2 beim Verlassen: nach silver-sct `format.md` ("predefined execution rules"), vermutet. Dateien mit nur einem Skript (13) haben keinen Takt, mit zwei (184) kein Verlassen.
- Die VM führt den Anweisungsbaum mit einem eigenen Rahmenstapel aus, damit ein Lauf anhalten und im nächsten Takt fortgesetzt werden kann: ruft eine Funktion als Anweisung `vm().request_wait()`, bleibt der Lauf vor dieser Anweisung stehen und wiederholt den Aufruf im nächsten `tick()` (Argumente neu berechnet), bis er nicht mehr wartet. Solange ein Lauf steht, startet `tick()` kein neues Skript 1. `leave()` und `run()` warten nie. Im Test (`vm_wait_and_vars`) geprüft.
- Befund: die Originalskripte brauchen das nicht. Belegt an allen Dateien: keine der 200 while-Bedingungen enthält einen Funktionsaufruf (die Schleifen laufen über Figurenlisten mit `get_next_char_from_list`, Zähler oder Datenfelder), und `is_char_standing` (37) steht in allen 370 Aufrufen als Wert in einer Bedingung, nie als Anweisung. Die Skripte warten über Zustandsvariablen, die Skript 1 in jedem Takt prüft, zum Beispiel `veranda.tsct`: `if(var VAR_30 == int 1) { if(call is_char_standing(var NIMP3)) { ...; var VAR_30 ++ } }`. Eine Funktion wie `char_walk_to` (24) muss also nur den Lauf anstoßen und sofort zurückkehren. Ob Dialoge (`start_dialog` 75) die Skripte anhalten, ist offen: in `veranda.tsct` folgt auf `start_dialog("TerImp", "NULL")` direkt `char_unfollow_char`, das spricht dafür, dass die Engine das Spiel (und damit die Takte) während des Dialogs anhält, nicht die VM.
- while: Abbruch nach `kMaxWhileIterations` = 1000 Durchläufen (silver-sct: "a finite number of iterations it can make before it times out"; die Zahl des Originals ist offen). Gezählt in `stats().while_limits`, im Lauf aller Dateien 0.
- Schutz: höchstens 32 verschachtelte Skriptaufrufe, höchstens 1.000.000 Anweisungen je Lauf (dann Abbruch, `stats().aborted`). Beides kommt in den Dateien nicht vor (Test).

## Anweisungen und Ausdrücke

- Ausdrücke werden in Lesereihenfolge ohne Vorrang ausgewertet (silver-sct `code.md`). Eigener Befund (einmalige Erhebung über alle Dateien): Ausdrücke mit mehr als einem Operator haben nur die Formen `a+b+c` (288), `a+b-c`, `a+b+c+d(+e)`, `a+b==c`, `a+b+c==d`, `a+b>=c`, `a-b>=c` und `Vergleich && / || Ausdruck`; bei allen ergibt die Lesereihenfolge dasselbe wie C-Vorrang. Ob das Original Vorrang kennt, bleibt offen, für die vorhandenen Skripte ist es gleichgültig.
- `&&` und `||` (Glied `6 op` mit eigenem Ausdruck rechts) werten die rechte Seite nur bei Bedarf aus (vermutet, deshalb steht sie vermutlich als eigener Ausdruck in der Datei). Ergebnis 0 oder 1, ebenso bei Vergleichen und `!`.
- switch springt auf die Anweisung des passenden Falls im Block und läuft bis `break` oder Blockende weiter (Durchfallen wie in C, vermutet; in `boilarea.sct` SCRIPT_17 teilen sich zwei Fälle einen Sprung). Ohne Treffer der Sonst-Fall, sonst nichts.
- break verlässt das nächste while oder switch im laufenden Skript; return beendet das laufende Skript (zurück zum Aufrufer).
- else gehört zur letzten If-Anweisung im selben Block, auch wenn dazwischen noch eine Anweisung steht (`la_conec.sct`, `steproom.sct`, vermutet).
- Die verschachtelten Skripte in `lmetalon/black_in` werden beim Ausführen von Skript 2 als innere Blöcke mit ausgeführt (der Block reicht so weit); ob das Original das auch tut, ist offen.

## Lauf aller Dateien

Test `vm_all_scripts`: jede der 461 Dateien mit eigener NullApi und eigenen Spielvariablen laden, Skript 0, 200 Takte Skript 1, Skript 2. Ergebnis (Stand oben): keine Ausnahme, kein Abbruch, keine while-Grenze, kein Datenzugriff außerhalb, keine Division durch 0; 90.325 Läufe, 511.145 Anweisungen, 17.037 Aufrufe von 75 verschiedenen Funktionen, Argumentzahl bei allen passend, etwa 0,1 s. Mit den Standardwerten der NullApi (keine Figur im Raum, Raumzustand 0) erreicht der Lauf nur einen Teil der Zweige; `is_char_handle_in_level` (9.535) und `randomize_int` (1.114) sind am häufigsten.

Einzeln geprüft: `boilarea.sct` gegen `out/boilarea.tsct` (on_load ruft `func_124`, `load_sound_set(64)`, `play_loaded_sound(1, -1, 64, 0)`, `load_sound_set(39)`; im Raumzustand 4 `func_c0(101, "gno", "boilintr")` und `put_item_in_position(&VAR_1, 57, 0, 0)` mit `VAR_1 = {-1810, -481, 263}`; on_exit zählt `room_state` von 4 auf 5) und `albert.sct` (Werte der Figur an `script_object`: STRENGTH 48, HP 30, ARMOUR_CLASS 42).

`-script-trace gno/veranda` schreibt die Aufrufe von Skript 0 und 50 Takten nach silver.log, zum Beispiel `Takt 0 S0 200 play_bgm("GNO")`, wie in `out/veranda.tsct`.

## Funktionen

Tabelle `engine/script/functions.cpp`, erzeugt einmalig mit einem Hilfsskript aus dem Katalog und einer Erhebung über alle Dateien. Belegt (Test `vm_function_table`): in den Dateien kommen 281 verschiedene Funktionen in 20.733 Aufrufen vor, jede Funktion hat in allen Aufrufen dieselbe Argumentzahl, und diese steht in der Tabelle. Der Katalog nennt 94 Namen; seine Argumentzahl weicht dreimal ab: 35 `char_approach_char_pos` (Spalte 2, Parameterliste dort 3, Dateien 3), 79 `set_char_init_state` (1, Dateien 2), 304 `char_unfollow_char` (2, Dateien 1). 32 Funktionen kommen nie vor, ihre Argumentzahl ist unbekannt (in `GameApi` bekommen sie die Argumente als Feld). "Rückgabe genutzt" heißt: mindestens ein Aufruf steht in einem Ausdruck (belegt); dass die übrigen nichts zurückgeben, ist nur vermutet.

Gruppen sind eigene Einteilung: bei benannten nach dem Namen, bei unbenannten vermutet aus den Fundstellen in silver-sct `func_refs/*.md` (Argumente wie Figurvariablen, Raumnamen, Tonverweise); was sich nicht zuordnen ließ, steht unter Sonstiges. Effekte und Zauber stehen bei Kampf. Stand aller Funktionen: Schnittstelle und NullApi, keine ist in der Engine nachgebaut. Namen nach Katalog sind dort selbst als teils geraten gekennzeichnet.

### Figur (115)

| Nr | Name | Arg. | Rückgabe genutzt | Aufrufe in den Dateien | Stand |
|---|---|---|---|---|---|
| 4 | `fn_4` | 2 |  | 9 | unbenannt, Gruppe vermutet |
| 8 | `create_waypoint` | 3 |  | 31 | Name nach Katalog |
| 12 | `fn_12` | 4 |  | 7 | unbenannt, Gruppe vermutet |
| 15 | `set_char_type` | 2 |  | 40 | Name nach Katalog |
| 16 | `add_waypoint_to_char` | 2 |  | 35 | Name nach Katalog |
| 19 | `fn_19` | 1 |  | 5 | unbenannt, Gruppe vermutet |
| 20 | `fn_20` | 2 | ja | 7 | unbenannt, Gruppe vermutet |
| 22 | `is_char_handle_in_level` | 1 | ja | 813 | Name nach Katalog |
| 24 | `char_walk_to` | 4 |  | 247 | Name nach Katalog |
| 26 | `char_walk_to_pos` | 2 |  | 336 | Name nach Katalog |
| 31 | `fn_31` | 2 |  | 1 | unbenannt, Gruppe vermutet |
| 32 | `set_char_running` | 1 |  | 388 | Name nach Katalog |
| 33 | `fn_33` | 2 |  | 8 | unbenannt, Gruppe vermutet |
| 34 | `set_char_walking` | 1 |  | 85 | Name nach Katalog |
| 35 | `char_approach_char_pos` | 3 |  | 4 | Name nach Katalog (Katalog: 2 Argumente) |
| 36 | `fn_36` | 3 |  | 1 | unbenannt, Gruppe vermutet |
| 37 | `is_char_standing` | 1 | ja | 370 | Name nach Katalog |
| 39 | `fn_39` | 1 |  | 3 | unbenannt, Gruppe vermutet |
| 40 | `fn_40` | 1 |  | 2 | unbenannt, Gruppe vermutet |
| 42 | `fn_42` | 2 |  | 48 | unbenannt, Gruppe vermutet |
| 43 | `fn_43` | 2 |  | 82 | unbenannt, Gruppe vermutet |
| 47 | `fn_47` | 1 |  | 2 | unbenannt, Gruppe vermutet |
| 50 | `fn_50` | 1 |  | 3 | unbenannt, Gruppe vermutet |
| 51 | `create_char_game_history_link` | 1 |  | 3 | Name nach Katalog |
| 53 | `char_turn_to_pos` | 2 |  | 444 | Name nach Katalog |
| 54 | `fn_54` | 4 |  | 46 | unbenannt, Gruppe vermutet |
| 55 | `fn_55` | 2 | ja | 22 | unbenannt, Gruppe vermutet |
| 59 | `fn_59` | 1 |  | 5 | unbenannt, Gruppe vermutet |
| 62 | `fn_62` | 1 |  | 1 | unbenannt, Gruppe vermutet |
| 63 | `clear_char_waypoints` | 0 |  | 7 | Name nach Katalog |
| 65 | `fn_65` | 2 | ja | 22 | unbenannt, Gruppe vermutet |
| 66 | `fn_66` | 2 | ja | 72 | unbenannt, Gruppe vermutet |
| 70 | `fn_70` | 2 |  | 117 | unbenannt, Gruppe vermutet |
| 71 | `fn_71` | 2 |  | 41 | unbenannt, Gruppe vermutet |
| 79 | `set_char_init_state` | 2 |  | 262 | Name nach Katalog (Katalog: 1 Argumente) |
| 80 | `fn_80` | 2 |  | 380 | unbenannt, Gruppe vermutet |
| 81 | `set_char_template` | 2 |  | 83 | Name nach Katalog |
| 83 | `fn_83` | 2 |  | 20 | unbenannt, Gruppe vermutet |
| 84 | `fn_84` | 2 |  | 5 | unbenannt, Gruppe vermutet |
| 85 | `fn_85` | 2 |  | 32 | unbenannt, Gruppe vermutet |
| 86 | `fn_86` | 2 |  | 2 | unbenannt, Gruppe vermutet |
| 92 | `fn_92` | 1 | ja | 139 | unbenannt, Gruppe vermutet |
| 93 | `fn_93` | 1 |  | 5 | unbenannt, Gruppe vermutet |
| 95 | `char_stop` | 1 |  | 91 | Name nach Katalog |
| 99 | `fn_99` | 2 |  | 10 | unbenannt, Gruppe vermutet |
| 101 | `fn_101` | 2 | ja | 20 | unbenannt, Gruppe vermutet |
| 102 | `get_char_handle_id` | 1 | ja | 161 | Name nach Katalog |
| 103 | `get_char_pos` | 1 | ja | 310 | Name nach Katalog |
| 104 | `fn_104` | 1 |  | 6 | unbenannt, Gruppe vermutet |
| 105 | `get_char_handle` | 1 | ja | 321 | Name nach Katalog |
| 106 | `get_char_movement_ptr` | 1 | ja | 52 | Name nach Katalog |
| 108 | `fn_108` | 1 | ja | 4 | unbenannt, Gruppe vermutet |
| 112 | `get_david_char` | 0 | ja | 200 | Name nach Katalog |
| 114 | `get_selected_hero` | 0 | ja | 73 | Name nach Katalog |
| 119 | `get_char_x` | 1 | ja | 3 | Name nach Katalog |
| 120 | `get_char_y` | 1 | ja | 15 | Name nach Katalog |
| 121 | `get_char_z` | 1 | ja | 1 | Name nach Katalog |
| 123 | `fn_123` | 1 | ja | 1 | unbenannt, Gruppe vermutet |
| 125 | `fn_125` | 1 |  | 6 | unbenannt, Gruppe vermutet |
| 126 | `get_next_char_from_list` | 0 | ja | 236 | Name nach Katalog |
| 128 | `fn_128` | 1 | ja | 5 | unbenannt, Gruppe vermutet |
| 135 | `fn_135` | 1 | ja | 7 | unbenannt, Gruppe vermutet |
| 136 | `fn_136` | 1 | ja | 46 | unbenannt, Gruppe vermutet |
| 140 | `fn_140` | 1 | ja | 10 | unbenannt, Gruppe vermutet |
| 141 | `fn_141` | 2 |  | 4 | unbenannt, Gruppe vermutet |
| 143 | `fn_143` | 1 |  | 7 | unbenannt, Gruppe vermutet |
| 146 | `fn_146` | 4 | ja | 17 | unbenannt, Gruppe vermutet |
| 147 | `create_char` | 4 | ja | 447 | Name nach Katalog |
| 148 | `fn_148` | 3 |  | 6 | unbenannt, Gruppe vermutet |
| 149 | `fn_149` | 3 |  | 14 | unbenannt, Gruppe vermutet |
| 152 | `fn_152` | 2 |  | 6 | unbenannt, Gruppe vermutet |
| 155 | `fn_155` | 3 |  | 16 | unbenannt, Gruppe vermutet |
| 161 | `fn_161` | 1 |  | 2 | unbenannt, Gruppe vermutet |
| 163 | `fn_163` | 1 |  | 1 | unbenannt, Gruppe vermutet |
| 166 | `fn_166` | 1 | ja | 10 | unbenannt, Gruppe vermutet |
| 167 | `fn_167` | 2 | ja | 1 | unbenannt, Gruppe vermutet |
| 168 | `is_char_at_pos` | 3 | ja | 51 | Name nach Katalog |
| 172 | `fn_172` | 1 | ja | 19 | unbenannt, Gruppe vermutet |
| 178 | `remove_char` | 1 |  | 183 | Name nach Katalog |
| 179 | `fn_179` | 2 |  | 1 | unbenannt, Gruppe vermutet |
| 183 | `load_anim` | 1 | ja | 245 | Name nach Katalog |
| 187 | `load_char_anim` | 2 |  | 28 | Name nach Katalog |
| 188 | `load_char` | 1 |  | 522 | Name nach Katalog |
| 194 | `fn_194` | 2 |  | 2 | unbenannt, Gruppe vermutet |
| 197 | `fn_197` | 1 |  | 9 | unbenannt, Gruppe vermutet |
| 198 | `fly_to_pos` | 3 |  | 26 | Name nach Katalog |
| 214 | `fn_214` | 1 |  | 18 | unbenannt, Gruppe vermutet |
| 217 | `fn_217` | 1 |  | 4 | unbenannt, Gruppe vermutet |
| 224 | `fn_224` | 2 | ja | 3 | unbenannt, Gruppe vermutet |
| 225 | `fn_225` | 2 |  | 13 | unbenannt, Gruppe vermutet |
| 226 | `fn_226` | 3 |  | 4 | unbenannt, Gruppe vermutet |
| 227 | `chars_face_opposite` | 2 |  | 18 | Name nach Katalog |
| 231 | `fn_231` | 2 |  | 2 | unbenannt, Gruppe vermutet |
| 234 | `fn_234` | 1 |  | 1 | unbenannt, Gruppe vermutet |
| 241 | `fn_241` | 2 |  | 10 | unbenannt, Gruppe vermutet |
| 245 | `fn_245` | 1 |  | 2 | unbenannt, Gruppe vermutet |
| 250 | `fn_250` | 1 |  | 21 | unbenannt, Gruppe vermutet |
| 252 | `fn_252` | 1 |  | 6 | unbenannt, Gruppe vermutet |
| 254 | `fn_254` | 1 |  | 7 | unbenannt, Gruppe vermutet |
| 256 | `fn_256` | 1 |  | 20 | unbenannt, Gruppe vermutet |
| 257 | `fn_257` | 1 |  | 1 | unbenannt, Gruppe vermutet |
| 262 | `fn_262` | 4 |  | 492 | unbenannt, Gruppe vermutet |
| 265 | `fn_265` | 2 |  | 10 | unbenannt, Gruppe vermutet |
| 266 | `set_char_lvl` | 2 |  | 31 | Name nach Katalog |
| 267 | `char_teleport_to_pos` | 3 |  | 62 | Name nach Katalog |
| 271 | `fn_271` | 2 |  | 9 | unbenannt, Gruppe vermutet |
| 288 | `fn_288` | 2 |  | 4 | unbenannt, Gruppe vermutet |
| 294 | `fn_294` | 1 | ja | 4 | unbenannt, Gruppe vermutet |
| 295 | `fn_295` | 1 | ja | 81 | unbenannt, Gruppe vermutet |
| 299 | `fn_299` | 2 | ja | 26 | unbenannt, Gruppe vermutet |
| 300 | `play_char_anim` | 3 |  | 306 | Name nach Katalog |
| 301 | `fn_301` | 1 |  | 1 | unbenannt, Gruppe vermutet |
| 304 | `char_unfollow_char` | 1 |  | 13 | Name nach Katalog (Katalog: 2 Argumente) |
| 305 | `char_follow_char` | 2 |  | 9 | Name nach Katalog |
| 306 | `fn_306` | 2 |  | 6 | unbenannt, Gruppe vermutet |

### Raum (22)

| Nr | Name | Arg. | Rückgabe genutzt | Aufrufe in den Dateien | Stand |
|---|---|---|---|---|---|
| 7 | `save_pos_to_room_memory` | 4 |  | 51 | Name nach Katalog |
| 14 | `remove_face` | 1 |  | 26 | Name nach Katalog |
| 44 | `char_exit_door` | 2 |  | 23 | Name nach Katalog |
| 64 | `set_door_particle_effect` | 4 | ja | 16 | Name nach Katalog |
| 77 | `fn_77` | 4 |  | 12 | unbenannt, Gruppe vermutet |
| 113 | `fn_113` | 4 |  | 7 | unbenannt, Gruppe vermutet |
| 124 | `fn_124` | 4 |  | 4 | unbenannt, Gruppe vermutet |
| 130 | `fn_130` | 2 | ja | 7 | unbenannt, Gruppe vermutet |
| 138 | `fn_138` | 1 | ja | 96 | unbenannt, Gruppe vermutet |
| 157 | `fn_157` | 4 | ja | 1 | unbenannt, Gruppe vermutet |
| 160 | `play_2d_anim` | 4 | ja | 325 | Name nach Katalog |
| 171 | `fn_171` | 2 | ja | 39 | unbenannt, Gruppe vermutet |
| 191 | `fn_191` | 3 | ja | 46 | unbenannt, Gruppe vermutet |
| 192 | `fn_192` | 3 | ja | 15 | unbenannt, Gruppe vermutet |
| 193 | `fn_193` | 4 |  | 2 | unbenannt, Gruppe vermutet |
| 203 | `fn_203` | 1 |  | 4 | unbenannt, Gruppe vermutet |
| 209 | `fn_209` | 1 | ja | 22 | unbenannt, Gruppe vermutet |
| 216 | `load_pos_from_room_memory` | 2 |  | 24 | Name nach Katalog |
| 230 | `fn_230` | 4 |  | 45 | unbenannt, Gruppe vermutet |
| 278 | `fn_278` | 3 |  | 63 | unbenannt, Gruppe vermutet |
| 279 | `set_scene_overwrite_act` | 3 |  | 72 | Name nach Katalog |
| 280 | `fn_280` | 3 |  | 17 | unbenannt, Gruppe vermutet |

### Gegenstand (14)

| Nr | Name | Arg. | Rückgabe genutzt | Aufrufe in den Dateien | Stand |
|---|---|---|---|---|---|
| 6 | `add_item_to_char` | 4 | ja | 567 | Name nach Katalog |
| 48 | `create_item` | 1 | ja | 39 | Name nach Katalog |
| 96 | `fn_96` | 2 |  | 4 | unbenannt, Gruppe vermutet |
| 97 | `char_remove_magic_and_weapons` | 1 |  | 31 | Name nach Katalog |
| 154 | `put_item_in_position` | 4 | ja | 27 | Name nach Katalog |
| 174 | `get_char_item_if_equiped` | 2 | ja | 11 | Name nach Katalog |
| 176 | `get_char_item_if_exists` | 2 | ja | 3 | Name nach Katalog |
| 181 | `remove_item_from_pie` | 1 |  | 7 | Name nach Katalog |
| 182 | `fn_182` | 2 |  | 6 | unbenannt, Gruppe vermutet |
| 184 | `load_item` | 1 |  | 78 | Name nach Katalog |
| 202 | `fn_202` | 3 |  | 3 | unbenannt, Gruppe vermutet |
| 229 | `toggle_or_use_char_item` | 2 |  | 14 | Name nach Katalog |
| 247 | `fn_247` | 2 |  | 8 | unbenannt, Gruppe vermutet |
| 253 | `fn_253` | 2 |  | 4 | unbenannt, Gruppe vermutet |

### Kampf (27)

| Nr | Name | Arg. | Rückgabe genutzt | Aufrufe in den Dateien | Stand |
|---|---|---|---|---|---|
| 1 | `fn_1` | 2 |  | 50 | unbenannt, Gruppe vermutet |
| 2 | `fn_2` | 1 |  | 47 | unbenannt, Gruppe vermutet |
| 13 | `char_play_attack_anim` | 4 |  | 11 | Name nach Katalog |
| 23 | `fn_23` | 2 |  | 63 | unbenannt, Gruppe vermutet |
| 25 | `fn_25` | 2 |  | 56 | unbenannt, Gruppe vermutet |
| 28 | `char_shoot_char` | 2 |  | 2 | Name nach Katalog |
| 29 | `char_shoot_bow` | 2 |  | 3 | Name nach Katalog |
| 30 | `fn_30` | 2 |  | 10 | unbenannt, Gruppe vermutet |
| 41 | `fn_41` | 1 |  | 12 | unbenannt, Gruppe vermutet |
| 58 | `fn_58` | 1 |  | 3 | unbenannt, Gruppe vermutet |
| 60 | `fn_60` | 1 |  | 20 | unbenannt, Gruppe vermutet |
| 67 | `kill_char` | 1 |  | 9 | Name nach Katalog |
| 72 | `freeze_enemy` | 1 |  | 162 | Name nach Katalog |
| 100 | `fn_100` | 4 |  | 1 | unbenannt, Gruppe vermutet |
| 129 | `get_num_of_enemies` | 0 | ja | 175 | Name nach Katalog |
| 150 | `create_enemy_through_door` | 4 | ja | 48 | Name nach Katalog |
| 151 | `create_enemy` | 4 | ja | 672 | Name nach Katalog |
| 164 | `run_enemy_generator` | 2 | ja | 277 | Name nach Katalog |
| 165 | `run_wandering_generator` | 2 | ja | 104 | Name nach Katalog |
| 199 | `char_attack` | 2 |  | 88 | Name nach Katalog |
| 232 | `play_tele_effect_at_pos` | 2 | ja | 19 | Name nach Katalog |
| 244 | `play_3d_fx` | 4 | ja | 99 | Name nach Katalog |
| 246 | `apply_effect_on_char` | 4 | ja | 138 | Name nach Katalog |
| 259 | `fn_259` | 1 |  | 11 | unbenannt, Gruppe vermutet |
| 260 | `fn_260` | 3 |  | 39 | unbenannt, Gruppe vermutet |
| 263 | `play_char_ai_script` | 2 |  | 305 | Name nach Katalog |
| 286 | `remove_effect` | 1 |  | 11 | Name nach Katalog |

### Ton (13)

| Nr | Name | Arg. | Rückgabe genutzt | Aufrufe in den Dateien | Stand |
|---|---|---|---|---|---|
| 88 | `stop_bgm` | 1 |  | 62 | Name nach Katalog |
| 89 | `fn_89` | 1 |  | 13 | unbenannt, Gruppe vermutet |
| 117 | `fn_117` | 4 |  | 1 | unbenannt, Gruppe vermutet |
| 127 | `fn_127` | 2 |  | 4 | unbenannt, Gruppe vermutet |
| 159 | `fn_159` | 2 |  | 9 | unbenannt, Gruppe vermutet |
| 162 | `play_loaded_sound` | 4 | ja | 1197 | Name nach Katalog |
| 189 | `load_sound_set` | 1 |  | 444 | Name nach Katalog |
| 200 | `play_bgm` | 1 | ja | 184 | Name nach Katalog |
| 236 | `fn_236` | 4 | ja | 55 | unbenannt, Gruppe vermutet |
| 251 | `fn_251` | 2 |  | 9 | unbenannt, Gruppe vermutet |
| 282 | `fn_282` | 2 |  | 46 | unbenannt, Gruppe vermutet |
| 284 | `set_sound_volume` | 2 |  | 400 | Name nach Katalog |
| 293 | `stop_playing_sound` | 1 |  | 32 | Name nach Katalog |

### Kamera (3)

| Nr | Name | Arg. | Rückgabe genutzt | Aufrufe in den Dateien | Stand |
|---|---|---|---|---|---|
| 94 | `is_not_force_scrolling` | 0 | ja | 39 | Name nach Katalog |
| 255 | `force_scroll_to_pos` | 1 |  | 58 | Name nach Katalog |
| 275 | `fn_275` | 2 |  | 26 | unbenannt, Gruppe vermutet |

### Dialog (6)

| Nr | Name | Arg. | Rückgabe genutzt | Aufrufe in den Dateien | Stand |
|---|---|---|---|---|---|
| 75 | `start_dialog` | 2 |  | 406 | Name nach Katalog |
| 110 | `load_next_dialog` | 2 | ja | 283 | Name nach Katalog |
| 223 | `resume_conversation` | 0 |  | 107 | Name nach Katalog |
| 264 | `fn_264` | 1 |  | 78 | unbenannt, Gruppe vermutet |
| 268 | `fn_268` | 2 |  | 144 | unbenannt, Gruppe vermutet |
| 269 | `load_dialog_by_number` | 3 |  | 284 | Name nach Katalog |

### Sonstiges (113)

| Nr | Name | Arg. | Rückgabe genutzt | Aufrufe in den Dateien | Stand |
|---|---|---|---|---|---|
| 0 | `fn_0` | 2 |  | 1 | unbenannt |
| 3 | `fn_3` | 0 |  | 2 | unbenannt |
| 5 | `fn_5` | ? |  | 0 | nie aufgerufen |
| 9 | `fn_9` | 1 | ja | 27 | unbenannt |
| 10 | `fn_10` | 1 | ja | 1 | unbenannt |
| 11 | `fn_11` | 0 |  | 1 | unbenannt |
| 17 | `fn_17` | ? |  | 0 | nie aufgerufen |
| 18 | `fn_18` | 1 |  | 1 | unbenannt |
| 21 | `fn_21` | 2 |  | 1 | unbenannt |
| 27 | `fn_27` | ? |  | 0 | nie aufgerufen |
| 38 | `fn_38` | 0 |  | 1 | unbenannt |
| 45 | `fn_45` | 1 | ja | 3 | unbenannt |
| 46 | `fn_46` | 2 |  | 1 | unbenannt |
| 49 | `fn_49` | ? |  | 0 | nie aufgerufen |
| 52 | `fn_52` | 1 |  | 52 | unbenannt |
| 56 | `fn_56` | 2 | ja | 5 | unbenannt |
| 57 | `fn_57` | ? |  | 0 | nie aufgerufen |
| 61 | `fn_61` | 0 |  | 3 | unbenannt |
| 68 | `fn_68` | 0 |  | 1 | unbenannt |
| 69 | `fn_69` | 1 |  | 5 | unbenannt |
| 73 | `fn_73` | 0 |  | 3 | unbenannt |
| 74 | `fn_74` | 0 | ja | 12 | unbenannt |
| 76 | `fn_76` | 0 | ja | 1 | unbenannt |
| 78 | `fn_78` | 1 |  | 21 | unbenannt |
| 82 | `fn_82` | ? |  | 0 | nie aufgerufen |
| 87 | `fn_87` | ? |  | 0 | nie aufgerufen |
| 90 | `fn_90` | 1 |  | 25 | unbenannt |
| 91 | `fn_91` | ? |  | 0 | nie aufgerufen |
| 98 | `alloc_space_in_general_heap` | 0 | ja | 5 | Name nach Katalog |
| 107 | `fn_107` | 2 |  | 3 | unbenannt |
| 109 | `fn_109` | 0 | ja | 104 | unbenannt |
| 111 | `fn_111` | 0 | ja | 42 | unbenannt |
| 115 | `fn_115` | 0 |  | 4 | unbenannt |
| 116 | `fn_116` | 0 | ja | 1 | unbenannt |
| 118 | `get_input_sys` | 0 | ja | 305 | Name nach Katalog |
| 122 | `fn_122` | ? |  | 0 | nie aufgerufen |
| 131 | `fn_131` | ? |  | 0 | nie aufgerufen |
| 132 | `fn_132` | ? |  | 0 | nie aufgerufen |
| 133 | `fn_133` | 0 |  | 4 | unbenannt |
| 134 | `fn_134` | 0 | ja | 11 | unbenannt |
| 137 | `fn_137` | ? |  | 0 | nie aufgerufen |
| 139 | `fn_139` | 0 | ja | 11 | unbenannt |
| 142 | `fn_142` | 0 |  | 1 | unbenannt |
| 144 | `fn_144` | 0 |  | 1 | unbenannt |
| 145 | `fn_145` | ? |  | 0 | nie aufgerufen |
| 153 | `fn_153` | 2 |  | 5 | unbenannt |
| 156 | `fn_156` | 2 |  | 11 | unbenannt |
| 158 | `fn_158` | 1 |  | 1 | unbenannt |
| 169 | `fn_169` | ? |  | 0 | nie aufgerufen |
| 170 | `fn_170` | 1 |  | 40 | unbenannt |
| 173 | `fn_173` | ? |  | 0 | nie aufgerufen |
| 175 | `fn_175` | 1 | ja | 20 | unbenannt |
| 177 | `fn_177` | 0 |  | 2 | unbenannt |
| 180 | `fn_180` | 1 |  | 5 | unbenannt |
| 185 | `fn_185` | 1 |  | 1 | unbenannt |
| 186 | `fn_186` | ? |  | 0 | nie aufgerufen |
| 190 | `fn_190` | ? |  | 0 | nie aufgerufen |
| 195 | `fn_195` | 0 |  | 1 | unbenannt |
| 196 | `fn_196` | ? |  | 0 | nie aufgerufen |
| 201 | `fn_201` | 0 |  | 4 | unbenannt |
| 204 | `fn_204` | 1 |  | 2 | unbenannt |
| 205 | `log_string` | 1 |  | 798 | Name nach Katalog |
| 206 | `log_var` | 1 |  | 172 | Name nach Katalog |
| 207 | `fn_207` | 4 |  | 1 | unbenannt |
| 208 | `fn_208` | 0 | ja | 7 | unbenannt |
| 210 | `fn_210` | 0 |  | 9 | unbenannt |
| 211 | `randomize_int` | 2 | ja | 871 | Name nach Katalog |
| 212 | `fn_212` | ? |  | 0 | nie aufgerufen |
| 213 | `reset_local_timer` | 0 |  | 306 | Name nach Katalog |
| 215 | `fn_215` | ? |  | 0 | nie aufgerufen |
| 218 | `fn_218` | 0 |  | 2 | unbenannt |
| 219 | `fn_219` | 0 |  | 20 | unbenannt |
| 220 | `fn_220` | 0 |  | 1 | unbenannt |
| 221 | `fn_221` | 0 |  | 1 | unbenannt |
| 222 | `fn_222` | 1 |  | 1 | unbenannt |
| 228 | `fn_228` | ? |  | 0 | nie aufgerufen |
| 233 | `fn_233` | ? |  | 0 | nie aufgerufen |
| 235 | `fn_235` | ? |  | 0 | nie aufgerufen |
| 237 | `fn_237` | 1 | ja | 2 | unbenannt |
| 238 | `fn_238` | 1 |  | 5 | unbenannt |
| 239 | `fn_239` | ? |  | 0 | nie aufgerufen |
| 240 | `fn_240` | 4 |  | 1 | unbenannt |
| 242 | `fn_242` | ? |  | 0 | nie aufgerufen |
| 243 | `fn_243` | 1 |  | 2 | unbenannt |
| 248 | `fn_248` | 2 |  | 7 | unbenannt |
| 249 | `fn_249` | 2 |  | 11 | unbenannt |
| 258 | `fn_258` | 1 |  | 9 | unbenannt |
| 261 | `fn_261` | ? |  | 0 | nie aufgerufen |
| 270 | `fn_270` | 0 |  | 3 | unbenannt |
| 272 | `fn_272` | 1 |  | 6 | unbenannt |
| 273 | `set_input_system` | 1 |  | 568 | Name nach Katalog |
| 274 | `fn_274` | 2 |  | 7 | unbenannt |
| 276 | `fn_276` | 1 |  | 26 | unbenannt |
| 277 | `fn_277` | 2 |  | 18 | unbenannt |
| 281 | `fn_281` | 2 |  | 1 | unbenannt |
| 283 | `fn_283` | ? |  | 0 | nie aufgerufen |
| 285 | `fn_285` | 0 |  | 47 | unbenannt |
| 287 | `set_input_sys_2_if_pos_occupied` | 2 |  | 13 | Name nach Katalog |
| 289 | `fn_289` | ? |  | 0 | nie aufgerufen |
| 290 | `fn_290` | 1 | ja | 62 | unbenannt |
| 291 | `fn_291` | 1 | ja | 5 | unbenannt |
| 292 | `fn_292` | 0 |  | 4 | unbenannt |
| 296 | `fn_296` | 2 |  | 1 | unbenannt |
| 297 | `is_local_timer_greater_than` | 1 | ja | 251 | Name nach Katalog |
| 298 | `is_local_timer_between` | 2 | ja | 2 | Name nach Katalog |
| 302 | `open_save_screen` | 1 |  | 49 | Name nach Katalog |
| 303 | `fn_303` | 1 |  | 30 | unbenannt |
| 307 | `fn_307` | 1 |  | 2 | unbenannt |
| 308 | `fn_308` | 0 |  | 12 | unbenannt |
| 309 | `fn_309` | ? |  | 0 | nie aufgerufen |
| 310 | `fn_310` | ? |  | 0 | nie aufgerufen |
| 311 | `fn_311` | ? |  | 0 | nie aufgerufen |
| 312 | `fn_312` | ? |  | 0 | nie aufgerufen |

## Belegt, vermutet, offen

Belegt (Test, alle 461 Dateien): einheitliche Argumentzahl je Funktion und Übereinstimmung mit der Tabelle; drei Abweichungen des Katalogs (35, 79, 304); Spielvariablen nur in den genannten Formen (Art 2 mit b bis 101, Art 4 mit bekannten Zeigern); keine while-Bedingung mit Aufruf, `is_char_standing` nur als Wert; Skripte rechnen mit Byteadressen; alle Dateien laufen mit Skript 0, 200 Takten und Skript 2 ohne Ausnahme, Abbruch oder Datenfehler gegen die NullApi; Operatorfolgen, bei denen Lesereihenfolge und C-Vorrang gleich sind (einmalige Erhebung, nicht im Test).

Vermutet: Ablauf Skript 0, 1, 2 (silver-sct); `script_time` zählt Takte; Art-4-Zeiger an `script_object`, Raum und Gebiet; Daten frisch je Raumbesuch; CURRENT_LEVEL und CURRENT_SCENE als Zeichenketten; Feldindex in Wörtern; Kurzschluss bei `&&` und `||`; switch fällt ohne break durch; else zur letzten If-Anweisung; Gruppen und Bedeutung der unbenannten Funktionen; Namen und Bedeutung der benannten (Katalog).

Offen: Durchlaufgrenze des Originals bei while; Einheit von `script_time`; Verhalten bei Division durch 0; Vorrang der Operatoren im Original; (geklärt in `docs/module-dialoge.md`: Skript 1 läuft während eines Dialogs weiter); ob die inneren Skripte in `black_in` beim Verlassen laufen; Bedeutung des zweiten Werts beim Funktionsverweis und von Funktion 207; Bedeutung der 187 unbenannten und der 32 nie aufgerufenen Funktionen; was die Funktionen im Spiel tun (Arbeit für die Integration).
