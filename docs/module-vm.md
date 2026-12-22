# Modul VM: Skript-Interpreter für die Raumskripte

Stand 02.12.2026, geprüft an der GOG-Fassung 1.23 deutsch (Build 22789). Code: `engine/script/` (`vm`, `game_api`, `functions`, `game_vars`, `null_api`), Test: `tests/test_vm.cpp` (Filter `vm_`), Protokoll in silver.exe: `-script-trace gebiet/raum` (`app/script_trace.cpp`). Der Leser der Dateien ist `engine/assets/script` (`docs/module-script.md`).

"Belegt" heißt: an allen 461 Dateien geprüft, steht im Test. "Vermutet" heißt: Deutung ohne Gegenprobe am Original. "Offen" heißt: unbekannt, die VM trifft eine benannte Annahme.

## Quellen

silver-reversing-sct von nadavshemesh (Stand `b4a1a8d`, ohne Lizenz, nur gelesen): `docs/sct/code.md` und `format.md` (Semantik der Anweisungen, Ablauf der Skripte 0, 1, 2), `docs/catalog/functions.md` und `func_refs/*.md` (Namen und Fundstellen der Funktionen), `docs/catalog/gamevars.md` und `sct/game/gamevar.c` (Spielvariablen), die Übersetzungen `out/*.tsct` zum Verständnis. Nichts davon ist übernommen oder ausgeführt. Die übrigen Kataloge (`items.md`, `enemies.md`, `characters.md`, `levels.md`, `sound.md`, `3d_fx.md`) beschreiben Werte der Argumente (Gegenstands-, Gegner-, Tonnummern); sie werden erst gebraucht, wenn die Engine die Funktionen nachbaut. `docs/console/console.md` beschreibt nur eine gepatchte Original-Exe mit Konsole für `log_string` (205) und `log_var` (206), das ist hier nicht verwendet.

## Schnittstelle für andere Bausteine

| Datei | Inhalt |
|---|---|
| `engine/script/vm.h` | `ScriptVm(GameApi&, GameVars&)`: `load(ScriptFile, "gebiet/raum", "gebiet")`, `enter()` (Skript 0), `tick(schritt = 1)` (Skript 1 oder angehaltener Lauf), `leave()` (Skript 2), `run(n)` (beliebiges Skript, etwa Figurenskripte). Für Funktionen: `read_string(adr)`, `read_word(adr, i)`, `write_word`, `data_var`, `describe(wert)`, `request_wait()`, `vars()`. Statistik `stats()`, Rückruf `set_trace()` |
| `engine/script/game_api.h` | `GameApi`: je Funktion 0 bis 312 eine virtuelle Methode (die Tabelle der GOG-Exe endet nach 308, `docs/ghidra.md`) mit Katalogname (`char_walk_to(char_ptr, x, y, z)`) oder `fn_<nr>`, nach Gruppen geordnet; ohne Überschreibung geht der Aufruf an `unhandled(nr, args, argc)`. `call_game_function()` verteilt nach Nummer. Während eines Aufrufs liefert `vm()` die laufende VM |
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

| Gruppe | Datei |
|---|---|
| Figur | `docs/vm/funktionen-figur.md` |
| Raum, Gegenstand, Kampf, Ton, Kamera, Dialog, Sonstiges | `docs/vm/funktionen-welt.md` |

## Belegt, vermutet, offen

Belegt (Test, alle 461 Dateien): einheitliche Argumentzahl je Funktion und Übereinstimmung mit der Tabelle; drei Abweichungen des Katalogs (35, 79, 304); Spielvariablen nur in den genannten Formen (Art 2 mit b bis 101, Art 4 mit bekannten Zeigern); keine while-Bedingung mit Aufruf, `is_char_standing` nur als Wert; Skripte rechnen mit Byteadressen; alle Dateien laufen mit Skript 0, 200 Takten und Skript 2 ohne Ausnahme, Abbruch oder Datenfehler gegen die NullApi; Operatorfolgen, bei denen Lesereihenfolge und C-Vorrang gleich sind (einmalige Erhebung, nicht im Test).

Vermutet: Ablauf Skript 0, 1, 2 (silver-sct); `script_time` zählt Takte; Art-4-Zeiger an `script_object`, Raum und Gebiet; Daten frisch je Raumbesuch; CURRENT_LEVEL und CURRENT_SCENE als Zeichenketten; Feldindex in Wörtern; Kurzschluss bei `&&` und `||`; switch fällt ohne break durch; else zur letzten If-Anweisung; Gruppen und Bedeutung der unbenannten Funktionen; Namen und Bedeutung der benannten (Katalog).

Offen: Durchlaufgrenze des Originals bei while; Einheit von `script_time`; Verhalten bei Division durch 0; Vorrang der Operatoren im Original; (geklärt in `docs/module-dialoge.md`: Skript 1 läuft während eines Dialogs weiter); ob die inneren Skripte in `black_in` beim Verlassen laufen; Bedeutung des zweiten Werts beim Funktionsverweis und von Funktion 207; Bedeutung der 187 unbenannten und der 32 nie aufgerufenen Funktionen; was die Funktionen im Spiel tun (Arbeit für die Integration).
