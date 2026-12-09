# Modul Kampf (Meilenstein 4)

Stand 02.12.2026, GOG-Fassung 1.23 deutsch, zusammengeführt mit Dialogen, Gegenständen, Magie und Spielständen (Abschnitte "Schaden und Heilung", "Spielstand", "Spielablauf"). Der Kampf gehört zur Spiellogik (`engine/game`, ohne Fenster, deterministisch): Angriffe als `Command::Action` mit Animation aus den Spieldaten, Trefferzeitpunkt und Treffergeometrie, Schaden über `engine/gamedata/rules.h`, Schild, Ausweichen, Treffer- und Todesanimation, Töne, Gegner-KI und mitkämpfende Gefährten, Tod von Gegnern, Helden und Gruppe. Dazu die Figuren aus `engine/gamedata` im Spielkern (statt der vorläufigen Heuristik) und der Übungskampf in `verdante/davhouse` bis zu seinem Skriptende.

"Belegt" heißt: an den Spieldaten oder Skripten geprüft, steht im Test (`tests/test_combat.cpp`, Filter `combat_`). "Vermutet" heißt: Deutung ohne Gegenprobe am Original. "Eigene Regel" heißt: das Original ist nicht belegbar, die Engine legt fest. "Offen" heißt: unbekannt.

## Quellen

- Spieldaten: Raumskript `levels/verdante/davhouse/davhouse.sct` mit seinen Dialogtexten (`davhouse.eng`, gelesen mit `silver.exe -dialog verdante/davhouse:<ereignis>`), Figurenskripte `chars/<name>/<name>.sct`, Tabellen aus `engine/gamedata` (`gen_anim.sct`, `weapons.sct`, `chartemp.sct`, `charstat.sct`), Tondateien unter `sound/`.
- silver-reversing-sct (nadavshemesh, ohne Lizenz, nur gelesen, nichts ausgeführt): `docs/catalog/functions.md` (Nummern und Namen: `char_play_attack_anim` 13, `set_char_type` 15, `kill_char` 67, `freeze_enemy` 72, `get_num_of_enemies` 129, `create_enemy` 151, `char_attack` 199, `play_char_ai_script` 263, `set_char_lvl` 266), `func_refs/*.md` (alle Aufrufstellen von 1, 2, 13, 15, 19, 25, 47, 55, 72, 92, 199, 210, 214), die Übersetzungen `out/davhouse.tsct`, `aftastep.tsct`, `atro1.tsct`, `david.tsct`, `grandad.tsct`, `sgrunt.tsct`.
- Handbuch der GOG-Fassung (`manual.pdf`): S. 6 und 7 Kampf (Strg plus Klick, Mausgesten, Ausweichen, Schild, Fernkampf, Umschalt-Zielhilfe, Nebenhelden greifen weiter an), S. 8 Spezialangriffe und Energiebalken, S. 11 Schilde.

## Aufbau

| Datei | Inhalt |
|---|---|
| `engine/game/combat.h/.cpp` | `CombatSystem` (setzt `CombatSink` um): Kämpfer je Figur (`Fighter`), Angriffe, Treffer, Schild, Ausweichen, Tod, Skriptfunktionen, Signale an den Spielablauf |
| `engine/game/combat_ai.cpp` | Gegner-KI und Gefährten: Ziel wählen, nähern, angreifen, abwehren, zurückweichen |
| `engine/game/combat_sounds.cpp` | Kampfgeräusche über `AudioSink::play_named` |
| `engine/game/combat_input.cpp` | Strg-Gesten von `ClassicInput`, `ModernInput`, `actor_at`, `camera_ground_axes` |
| `engine/game/combat_state.cpp` | Kampfzustand im Spielstand (Version 5), Neuaufbau für ältere Stände |
| `engine/game/animation_set.*` | `CharacterLibrary` nimmt Modell, Bewegung, Werte und Figurnummer aus `engine/gamedata` (Rückfall: Heuristik) |
| `app/game_combat.h/.cpp` | Waffe und Schild an Figuren außer Helden, Lebensbalken über Gegnern, Rückrufe für Heldentod und Tod der Gruppe (Log), Autopilot `-combat-bot` |

Haken in gemeinsamen Dateien (klein, abgegrenzt): `sinks.h` (`CombatSink` erweitert, `AudioSink::play_named`), `command.h` (`Action::Ranged`, `has_point`), `game_session.*` (Kampffelder an `Actor`, `CombatSystem` als Freund und Besitz der Session, Aufrufe in Takt, Raumwechsel, Figur anlegen, `input_system()`), `game_api_impl.*` (Kampfabschnitt, `unhandled` an `CombatSink::script_call`, Gegenstandsfunktionen ohne `ItemSink`-Antwort ebenfalls, Tote zählen nicht in `get_char_handle`, `fn_25`), `damage.cpp` (Schaden und Heilung über den Kampf), `sinks.h` (`ItemSink::hero_equipment`, `shield_worn`), `items_system.*` (Ausrüstung für den Kampf), `savegame.*` (Version 5), `input.*` (Gestenzustand, `Hover::Kind::Enemy`, `InputFrame::key_down`), `app/game_view.cpp` (Optionen, Eingabeskript, Ton, Anhänge, Overlay, Zeiger, in `GameView`), `app/game_shell.cpp` (Steuerschema, Game Over, `-combat-bot`).

`GameSession` legt das `CombatSystem` selbst an, wenn kein `CombatSink` übergeben wird; ein Test kann eine abgeleitete Fassung übergeben. Alle Skriptfunktionen ohne eigene Methode in `GameApiImpl` gehen erst an `CombatSink::script_call`, dann an `NullApi`. Überschreibt ein anderer Baustein später eine dieser Funktionen in `GameApiImpl` (zum Beispiel `get_char_item_if_equiped` die Gegenstände), gilt automatisch dessen Fassung.

## Figuren aus den Spieldaten

`CharacterLibrary::get` füllt `game::AnimationSet` jetzt aus `GameDatabase::character(Ordner)`: Modell, Bewegungsplätze 0, 2 und 8 (mit den Überschreibungen der Figur und der Dateisuche im Figurenordner), HP und MAGIC, Figurnummer aus `charstat.sct`, Fortbewegung je Bild aus dem Weg eines Zyklus. Die Datenbank wird je Spielverzeichnis einmal im Prozess geladen (rund 340 ms) und von allen Sessions geteilt. Die Heuristik aus der dritten Runde bleibt Rückfall für Kennungen ohne Eintrag (`provisional = true`).

Belegt (Test `combat_data`):
- David kommt aus den Spieldaten, Figurnummer 65536, HP 96.
- Gegner sind sichtbar: `create_enemy(98, ...)` in davhouse act1 ergibt `hgrandad.` mit `chars/grandad/grandad.chr` und der Figurnummer 393216 aus `charstat.sct`.
- Figurnummer eines Gegners = Nummer aus `charstat.sct` + zweites Argument von `create_enemy`. Beleg: davhouse act2 legt die Grunts mit `create_enemy(156, 0..3, ...)` an und wartet am Ende auf `!is_char_handle_in_level(4128768) && !is_char_handle_in_level(4128771)`; `sgrunt` hat 4128768 = 63 << 16, die beiden Nummern gehören zu den Grunts mit id 0 und 3, genau den zweien, die nach Fuges Abgang übrig bleiben.

## Angriffe

### Angriffscodes (belegt)

Wort 0 eines Angriffssatzes in `gen_anim.sct` ist der Angriffscode. Nach einem Angriff steht er im Objektfeld `character_combat_p` + 44 (silver-sct schreibt "+11", Wortversatz). Das Übungsskript in davhouse act2 zeigt jede Übung vor, gibt den Hinweis `start_dialog("SYSTEM", <übung>)`, wartet mit `fn_55(David, 3)` auf einen Angriff, liest `character_combat_p+11` und lobt nur bei diesem Code:

| Hinweis | Code verlangt | Platz | Animation (David) | Handbuch S. 6, 7 |
|---|---|---|---|---|
| `attack` | 28 | 0 | RChop (`chars/anims/rchop.anm`) | Quick slash, Strg plus Klick |
| `lunge` | 29 | 10 | lstab (`chars/david/lstab.an2`) | Lunge, Maus nach vorn |
| `swipe_r` | 31 | 14 | revslice (`chars/david/revslice.an2`) | Right swipe, Maus nach rechts |
| `swipe_l` | 30 | 12 | HeadChop (`chars/david/headchop.an2`) | Left swipe, Maus nach links |
| `turn` | 16 oder 17 | 16, 17 | rslc180a/c | vermutet: Backslash, Maus nach hinten |

Damit widerlegt das Skript die vorläufige Deutung in `docs/module-spieldaten.md`, Platz 14 (revslice) sei die Rückhand und 16/17 die Schwünge: 14 ist der Schwung rechts, 12 der Schwung links. Dass "turn" die Rückhand des Handbuchs ist, ist vermutet: das Handbuch kennt genau vier Richtungen und den schnellen Hieb, die Übung lehrt genau fünf Angriffe, und der Großvater erklärt sie mit Gegnern, die "dich eher von hinten angreifen" (`T_DvdGra`). Code 32 (slashup, Platz 18) kommt in keinem Skript vor (offen).

Weitere Belege aus derselben Übung: `fn_55(Figur, 26)` ist Ausweichen ("dodge"), `fn_55(Figur, 24)` Schild oben ("shield", länger als 10 Takte gehalten). Das Objektfeld `character_combat_p` + 60 (silver-sct "+15") wird gesetzt, wenn die Figur getroffen wurde: das Skript zählt im Übungskampf die Treffer am Großvater (VAR_56) und an David (VAR_57) und wählt bei VAR_56 > VAR_57 `N_DvdJen` ("Und, wer gewinnt?" David: "Ich natürlich!"), sonst `S_DvdJen` ("ziemlich ausgeglichen").

### Ablauf eines Angriffs

1. Befehl `Command::Action` (Spieler) oder KI oder `char_play_attack_anim` (13, Skript). Ohne Ziel wählt die Logik den nächsten Feind im Kegel ±60 Grad innerhalb der 1,6-fachen Reichweite (eigene Regel); ein angeklickter Feind außer Reichweite wird erst angelaufen, dann geschlagen (Handbuch S. 7: "the selected heroes will move to attack"; verfällt nach 6 s oder wenn der Spieler woanders hinschickt).
2. Animation: eigene Angriffe der Figur (Überschreibung, Gruppe -1), sonst die allgemeine Tabelle in der Gruppe nach Waffe: 0 Fäuste ohne Waffe, 3 für Handwaffen mit Wort 5 = 2, sonst 2 (eigene Wahl; welche Gruppe das Original nimmt, ist offen). David löst in Gruppe 2 alle fünf Übungscodes auf (Test).
3. Trefferzeitpunkt: das Bild aus Wort 5 des Angriffssatzes (RChop 9, lstab 18, HeadChop 11, revslice 11, rslc180a 7, rslc180c 13), ohne Angabe 45 % der Animation. Wörter 5 und 6 sind vermutet das Trefferfenster (`docs/module-spieldaten.md`). Gegenprobe im Test `combat_hit_frame`: bei allen vier gemessenen Schwertangriffen ist Davids Schwertknoten 39 im Trefferbild weiter von der Körperachse entfernt als zu Beginn (RChop 15 nach 21, lstab 15 nach 36, revslice 15 nach 37, HeadChop nur 15 nach 16). Das stützt die Deutung, beweist sie nicht.
4. Treffergeometrie (eigene Regel): Reichweite = Arm 70 (David ist 143 breit; größere Figuren entsprechend mehr) + Waffe (Wort 15, Kurzschwert 160; ohne Wort 15 120, ohne Waffe 30), gemessen bis zum Rand des Ziels (halbe Breite oder Tiefe aus dem Modell). Winkel relativ zur Blickrichtung (+ = links, bei Blick nach +z liegt links +x, David hat LFoot bei +x): schneller Hieb ±50, Ausfall ±30 mit 1,35-facher Reichweite, Schwung links -30 bis +110, Schwung rechts -110 bis +30, Drehhieb hinten (|Winkel| ab 100), Spezial rundum mit 1,2-facher Reichweite. Höhe: siehe unten. Körper an Körper trifft jeder Hieb. Wen der Hieb trifft, ist belegt (Exe `0x47fc70`, `0x484490`): die Exe führt Listen nach Vorsilbe h, f, n und b (`0x48a4e0`, `set_char_type` hängt um, `0x49c220`); ein Gegner trifft Helden und Neutrale, alle anderen treffen Gegner, Dinge (b) trifft niemand. Offen: ein Gegner mit dem Merker 0x20000 im Feld + 0x18 trifft auch Gegner (nicht umgesetzt). Skriptfunktion 226 (Opcode 12 der Befehlslisten) schlägt in Blickrichtung (`0x4a17a0`), 234 lässt die Figur sterben (`0x4ca130`; dass die Todesroutine für jede Figur die übliche ist, ist vermutet).
   Höhe und Abstand (belegt, Exe GOG 1.23): ob eine Figur nah genug zum Zuschlagen ist, entscheidet der Abstand im Raum, also mit Höhe (`0x48c700` füllt die Abstandstabelle mit `0x4db180`), abzüglich beider Körperradien gegen die Reichweite des Angriffs (`0x483aa0`, `0x487fa0`). Am Hang geht die Figur deshalb von selbst näher heran (winter/icecave4). Der Treffer (`0x484490`, `0x493720`) verlangt, dass die Hüfte des Angreifers oder ein Punkt des Waffenschwungs in der Höhe des Ziels liegt (Hüfte des Ziels plus minus halbe Körperhöhe, `character_stats_p` + 48) und prüft dann in der Ebene ein Dreieck aus Angreifer und Schwung gegen den Körperradius (+52). Vermutet oder vereinfacht: statt Hüfte und Schwung gilt hier, dass sich die Körperhöhen von Angreifer und Ziel überschneiden; in der Ebene bleiben Reichweite, Winkel und der Radius aus dem Modell (eigene Regeln).
5. Trefferchance und Schaden aus `rules.h`: `hit_chance` (75 % + DEX-Unterschied / 2 - Rüstung / 4), `melee_damage` (Waffenwert der Angriffsart + STR / 10, Streuung 80 bis 120 %), `apply_armour`. Beispiel belegt im Test: David gegen Grunt, Kurzschwert 7 + 46/10, Rüstung 6: 10 Schaden. Das gilt für Hiebe; Geschosse und Zauber siehe "Schaden von Geschossen und Zaubern".
6. Abwehr: während der Ausweichanimation kein Schaden (Handbuch S. 7, eigene Regel); Schild oben und Angreifer vor dem Verteidiger (±90 Grad): `shield_absorb`, der Schild verliert Stärkepunkte (Holzschild 40), bei 0 zerbricht er (Handbuch S. 11).
7. Treffer: Lebenspunkte im Objektfeld `character_stats_p` + 28 (so wirken Zuweisungen wie `gamevar HP = int 8` in aftastep), `character_combat_p` + 60 = 1, Trefferanimation nach Richtung (21 HitFace vorn, 65 HitBack, 66 HitL, 67 HitR; vermutet nach den Namen), Töne.
8. Drehhiebe (16, 17) enden mit der Figur 180 Grad gedreht (eigene Wahl nach den Namen; die Darstellung dreht Knoten 0 nicht mit, ob die Animation selbst die Drehung trägt, ist offen).

### Seiten und Übungskampf

`set_char_type` (15) setzt die Seite. Belegte Werte: 8 Feinde (burntedg, metleft), 131072 vorher friedlich (outertav, libarea1), 4 David nach dem Übungskampf, 0x04000008 Großvater und 0x04000004 David im Übungskampf, 0x00620004 Großvater danach. Deutung (vermutet): Bit 8 Feind, Bit 4 Held oder Verbündeter, 131072 neutral. Belegt (Exe `0x4bb3a0`, Karte 3500): trägt der Getroffene 0x04000000, bucht die Exe keinen Schaden, im Übungskampf verliert also niemand Lebenspunkte. Ohne Typ: Helden der Gruppe Heldenseite, Gegner mit Vorsilbe `f` Feinde, alle anderen neutral (der Großvater `hgrandad.` ist bis zum Übungskampf kein Feind).

## Skriptfunktionen

| Nr | Name (silver-sct) | Umsetzung | Stand |
|---|---|---|---|
| 13 | `char_play_attack_anim(Figur, Code, Lage, ?)` | Angriff mit diesem Code in Richtung der Lage, trifft nur Feinde | Code belegt, Rest vermutet |
| 15 | `set_char_type(Figur, Typ)` | Seite, siehe oben | Werte belegt, Bits vermutet |
| 19 | `func_13` | ausweichen | vermutet: davhouse zeigt es vor dem Hinweis "dodge", vivinsid an David |
| 47 | `func_2f` | Schild 1,5 s heben | vermutet: Vorführung act1, vivinsid |
| 55 | `func_37(Figur, Zustand)` | 3 Angriff, 6 tot, 24 Schild, 26 Ausweichen, 13 normal | 3/24/26 belegt, 6 belegt (Exe `0x49ced0` vergleicht Figurfeld + 0x14, 6 setzen nur die Todesroutinen), 13 vermutet (Anfangszustand von `create_char`) |
| 92 | `func_5c(Figur)` | 1, wenn keine Einmal-Animation und kein Kampfzug läuft | vermutet (133 Aufrufe, wartet nach `play_char_anim` und nach Davids Übungshieb) |
| 210 | `func_d2()` | Dialog und Textfeld wegräumen, das Eingabesystem bleibt | belegt (Exe `0x4a1510`) |
| 30 | `char_cast_at_char(Figur, Ziel)` | die Figur wirkt ihre Kugel (Gegenstand 0 bis 7, sonst die des Gegnertyps) auf das Ziel, ohne Kosten | belegt: Auftrag an die Figur (Exe `0x451090`, Ablauf `0x47ce40`); ohne Kosten eigene Regel |
| 101 | `get_char_state_value(Figur, 2)` | KI-Zustand eines Endgegners (nur dragade: 4, sobald der Auftritt läuft) | Lesestelle belegt (Exe `0x451850`), Wert vereinfacht |
| 214 | `func_d6(Figur)` | Angriff beenden | vermutet: Ende des Übungskampfs, vor `char_walk_to` des Großvaters |
| 1 | `func_1(Figur, -1)` | Figur hält still (KI aus) | vermutet: direkt nach `create_enemy` für Großvater, Fuge und Grunts; andere Werte (8192, 1, 4) offen |
| 2 | `func_2(Figur)` | KI an, sucht im ganzen Raum | vermutet: die zwei übrigen Grunts greifen danach an |
| 67 | `kill_char` | Tod mit Todesanimation | vermutet |
| 72 | `freeze_enemy` | KI aus | vermutet (aftastep: Leutnants warten auf das Skript) |
| 81, 263 | `set_char_template`, `play_char_ai_script` | KI an | vermutet: swamp7 friert die Sumpfwesen ein und weckt sie mit diesen beiden, wenn David einen Bereich betritt; die KI-Tabelle von 263 ist offen |
| 129 | `get_num_of_enemies` | lebende Feinde | vermutet |
| 150, 151 | `create_enemy(_through_door)` | Figur aus `chartemp.sct`, Ausrüstung, Figurnummer | belegt (oben) |
| 174 | `get_char_item_if_equiped` | `ItemSystem` (Rucksack); nur ohne Gegenstände-Baustein aus der Kampfausrüstung | Rückfall für Sessions ohne `ItemSink` (Tests) |
| 199 | `char_attack(src, dest)` | festes Ziel, auch ohne KI und gegen Nichtfeinde | vermutet (davhouse Übungskampf) |
| 266 | `set_char_lvl` | `rules::stats_at_level` aus den Grundwerten der Figur (höchstens Stufe 16), Leben und Magie voll | belegt, Exe 0x48bea0 |
| 25 | `func_19(Figur, Ziel)` | zum Ziel gehen, 120 davor stehen | vermutet: davhouse wartet danach mit `is_char_at_pos(..., 300)` |
| 109, 223 | `func_6d`, `resume_conversation` | `DialogRunner` (`docs/module-dialoge.md`) | Beleg: `grafug` hat BREAK1, BREAK2, ..., das Skript wartet nach `start_dialog` auf 1, nach jedem `resume_conversation` auf 2, 3, 4; der Übungskampf läuft damit durch (Test) |

Nicht umgesetzt: die Bereichsprüfungen `func_d1`/`func_8a` (wecken in swamp7 die Sumpfwesen; ohne sie wachen angehaltene Feinde erst auf, wenn sie getroffen werden, eigene Regel), `fn_23` (func_17, vermutet "drehe dich zu"), Fallenlassen von Gegenständen (`EnemyItem::dropped`).

## Grundwaffe und Ausrüstung

Skript 0 von David, Großvater, Sekune und Vivienne ruft `fn_84(script_object, 16)`, Jug `fn_84(script_object, 20)` (belegt, Erhebung über die Übersetzungen; die Engine liest den Aufruf selbst mit einer eigenen VM und `set_trace`). Vermutet: die Waffe, die die Figur von Haus aus führt.

Ausrüstung der Helden: der Rucksack (`ItemSystem`, `docs/module-gegenstaende.md`) ist die Quelle. `CombatSystem` fragt in jedem Takt `ItemSink::hero_equipment` und gleicht Waffe, Fernwaffe und Schild mit `equip`/`unequip` ab: Schaden (Waffenwert), Reichweite (Wort 15) und Schildstärke folgen dem Kreismenü. Die Stärke des Schilds steht im Gegenstand (`ItemInstance::strength`); fängt der Schild einen Hieb, meldet der Kampf die neue Stärke über `ItemSink::shield_worn`, bei 0 zerbricht der Schild und verschwindet aus dem Rucksack (Handbuch S. 11, Verschwinden eigene Regel). Nichts ausgerüstet heißt Fäuste; die Grundwaffe aus `fn_84` gilt nur ohne Gegenstände-Baustein (Tests, fremde Senken) und für Helden mit leerem Rucksack (etwa ein Gefährte, dem noch nichts gegeben wurde; eigene Regel, damit er nicht mit Fäusten kämpft). Gegner behalten die Kampfausrüstung aus `chartemp.sct` ("ausgerüstet" = 1). Test `items_combat_equipment`: ohne Ausrüstung keine Waffe; Kurzschwert und Holzschild im Kreismenü ausgerüstet ergeben Waffe 16 mit größerer Reichweite und Schild 48 mit voller Stärke; eine im Rucksack gesenkte Stärke gilt im nächsten Takt; abgelegt wieder ohne Waffe.

davhouse act2 fragt mit `get_char_item_if_equiped(David, 16)` nach dem Kurzschwert (belegt, Skript): im echten Spiel muss David es also ausrüsten. Das neue Spiel gibt ihm Kurzschwert und Holzschild nicht ausgerüstet (`ItemSystem::new_game`, eigene Regel des Gegenstände-Bausteins). Befund beim Zusammenführen: davhouse act1 nimmt beim Verlassen das Kurzschwert wieder aus dem Rucksack (`_on_exit`, room_state 1: `remove_item_from_pie(shrtswrd)` mit `shrtswrd = create_item(16)`, das bei `ItemSystem` die Kennung des Schwerts im Rucksack liefert), und davinner wartet mit `fn_175(16)` darauf, dass ein Schwert im Raum liegt (setzt `global_inventory_p` und legt eine Truhe `btreasure` an). Wie David das Schwert dort zurückbekommt (Truhe, `global_inventory_p`), bildet der Gegenstände-Baustein noch nicht nach (offen); im echten Spiel bleibt act2 deshalb beim Hinweis `Grachase` hängen. Der Autopilot gibt David das Kurzschwert in davinner selbst und rüstet Schwert und Schild aus.

Darstellung: Helden mit den Gegenständen aus dem Rucksack (`GameItemsUi::decorate`, Knoten aus Wort 6), andere Figuren mit der Kampfausrüstung (`combat_attachments`, Waffe an Knoten 39, Schild an Knoten 41, `docs/module-szene.md`, vermutet), Modell aus `ItemInfo::model`.

## Geschosse (Pfeile und Wurfwaffen)

`engine/game/combat_shots.cpp`. Beim Abschussbild entsteht ein Geschoss (`CombatSystem::shots()`), Schaden gibt es erst beim Treffer.

Belegt an der Exe (GOG 1.23):

- Die Geschossart folgt aus Wort 13 der `item_table` (`0x4815c0`, `0x481b60`): Schleuder 32 Art 1, Messer 34 Art 2, Kurzbogen 36 Art 3, Langbogen 38 Art 4, Äxte 40 Art 28, Bomben 42 Art 29, Feuerbogen 44 Art 5, Glaive 46 Art 31, Mondmine 65536 Art 44, Zahn 196608 Art 46. Die Tabelle `0x6b9698` (72 Byte je Art) gibt Länge, Weg je Takt (45, 35, 45, 60, 45, 20, 60, 45, 30, 30), Bahn und den Satz in `damage.sct`.
- Bahnen (`0x475eb0`, `0x4770e0`): gerade, oder im Bogen mit Gravitation 0,5 je Takt; die Steigung rechnet `0x4747d0` aus Abstand, Höhe und Tempo (45 Grad, wenn das Ziel zu weit ist). Gezielt wird auf den Rumpf der Figur oder den angeklickten Punkt, ohne Zielsuche und ohne Trefferwurf.
- Je Takt zuerst die Figuren (`0x474c90`, `0x478050`: Körper aus Radius + 52 und Höhe + 48 der Figurenwerte), dann die Flächen. Schützen der Gruppe und Neutrale treffen Gegner und Neutrale, Gegner treffen alle drei Listen. Den Schützen selbst erst ab 20 Takten. Ein Geschoss trifft eine Figur.
- Flächen (`0x492930`): jede Fläche des Raums hält an, aber nur von vorn (gegen ihre Normale); Türflächen nur, wenn die Tür verschlossen oder tot ist (Merker 1 oder 4 ohne 8). Hat die Fläche in Byte 1 die Art 18 bis 25, steht sie danach in `global_collision_type`. Alle 21 Zielflächen der Spieldaten sind von vorn die erste Fläche (Test `combat_target_zones`).
- Pfeile, Schleudersteine, Messer und Äxte (Arten 1 bis 5, 28) lassen den Getroffenen nicht zucken, er läuft weiter (Tabelle `0x6ba890`).

Vermutet, vereinfacht oder eigene Regel: Abschuss auf zwei Dritteln der Körperhöhe (die Exe nimmt den Knoten der Waffe), Rumpfziel auf halber Höhe; unter mehreren Flächen zählt die nächste (die Exe nimmt die erste aus ihrem Suchraster); Geschosse bleiben nicht stecken und prallen nicht ab; Bomben, Mondmine und Zahn ohne Explosion, die Glaive kehrt nicht zurück; Ausweichen und Schild wie bei Hieben; Pfeile als Strich gezeichnet.

### Schaden von Geschossen und Zaubern

`rules::shot_damage` und `rules::area_damage`, Test `gamedata_damage_formula`.

Belegt an der Exe (`0x495c10`, `0x4958f0`):

- Satz in `damage.sct`: Wort 0 Stufe, Wort 1 Grundschaden Geschoss, Wort 2 Grundschaden Fläche, Wort 3 wählt WISDOM (0) oder STRENGTH, Wort 4 Höchstwert (0 keiner).
- Pfeile und Wurfwaffen: es zählt RANGED, der Grundschaden wächst je Stufe um ein Fünftel plus die Stufennummer. Liegt die Stufe über der Grenze der Waffe (Wort 21 des Gegenstands), zählt die Grenze als Stufe und RANGED der Stufe 1, je Stufe um ein Fünftel gewachsen.
- Zauber (Merker 31 der Geschossart): der Grundschaden wächst je Stufe um 15 %.
- Treffer = Wert / Teiler der Stufe (`0x6baad8`: 40, 52, 68, 88 bis 2047) x Grundschaden. Gegner unter der Stufe aus Wort 0 treffen anteilig schwächer, mindestens 1. Davon 80 % fest plus 1 bis 40 % gewürfelt, danach der Höchstwert.
- Fläche: Wort 2 wächst je Stufe um ein Fünftel, die Abschwächung unter der Stufe aus Wort 0 gilt für jeden.
- Rüstung zählt bei beidem nicht (`0x4bb3a0`).

Offen oder vereinfacht: Ausweichen halbiert in der Exe, hier wehrt es ganz ab; Mondmine und Zahn haben keinen direkten Grundschaden und ihre Explosion fehlt, sie treffen weiter nach `rules::ranged_damage` mit Rüstung.

### Element-Masken (Karte 3583)

Belegt an der Exe (`0x4bb3a0`) und an den Daten:

- Jede Figur hat vier Masken in `character_stats_p`: + 108 immun, + 112 heilt, + 116 mal 1,81, + 168 mal 0,22. Skript 0 von rund 45 Gegnern setzt sie, `chains/chain` und `rain/river` ändern sie, KI-Funktionen auch.
- Das Element eines Treffers: Waffe Wort 4 (Klingen 0x200000, Hammer 0x100000), ohne Waffe 0x80000, Geschossart + 0x40 (Schleuder 0x10000, Bögen 0x20000, Messer und Äxte 0x200000), Zauber `damage.sct` Wort 10.
- Reihenfolge: heilt (Schaden wird gutgeschrieben), immun (0), mal 1,81 (auch Spezialangriffe 20 bis 27 gegen eine Schwäche in 0xff00), mal 0,22 mit mindestens 1 (auch Geschosse ohne Merker 31 der Geschossart gegen eine Maske in 0xff00). Bei Heilung und Immunität zuckt das Ziel nicht.

Vereinfacht: die Masken wirken hier nach Schild und Rüstung, in der Exe davor. Nicht gebaut: 1,81 gegen eine Schwäche in 0x800000 bei Geschossen mit Merker 0x10 (kein Eintrag der Geschosstabelle trägt ihn, wer ihn setzt, ist offen). Spielstände vor diesem Stand tragen keine Masken für Figuren, die schon im Raum standen. Test `combat_element_masks`.

Tests `combat_shot_faces`, `combat_arrow_flies`, `combat_target_zones`.

Ein Angriffsklick geht heran, sobald der Gegner weiter als die Reichweite des Hiebs steht (eigene Regel, Test `combat_reach`). Vorher lag die Grenze beim 1,1-fachen, dazwischen schlug der Held dauerhaft in die Luft (17_kloster, lmetalon/boar_two).

## KI

Jede Figur außer dem primären Helden entscheidet alle 4 Takte (0,2 s), solange keine Skriptanimation läuft und sie nicht durch einen Ausgang geht:

- Ziel: festes Ziel aus `char_attack`, sonst das bisherige, sonst der nächste Feind. Feinde bemerken Helden in 1.200 Einheiten; freigelassen (`fn_2`) oder getroffen suchen sie im ganzen Raum. Gefährten und Verbündete greifen Feinde in 900 Einheiten an, aber nur solche, die selbst handeln (nicht durch `fn_1`/`freeze_enemy` angehalten), damit sie keine Zwischenszene stören.
- Annähern bis 80 % der Reichweite (ab 600 laufend), neuer Weg alle 10 Takte. Während des Kampfs (`Actor::engaged`) folgen Gefährten nicht dem primären Helden, Streifen ruhen.
- In Reichweite: zum Ziel drehen; läuft gegen die Figur ein Angriff, der noch nicht getroffen hat, wehrt sie mit einer Wahrscheinlichkeit ab (Schild, sonst ausweichen); sonst Angriff (50 % schneller Hieb, 15 % Ausfall, je 15 bis 20 % Schwung rechts und links) und danach eine Pause.
- Rückzug: Feinde mit wenig Lebenspunkten laufen 500 Einheiten weg und kehren nach 2 s zurück.
- Fernkampf mit ausgerüsteter Fernwaffe ab 350 Abstand (BowShoot, Abschuss bei 60 % der Animation; Flug und Schaden siehe "Geschosse").

Angriffslust aus `chartemp.sct` Schlüssel 7 (`EnemyType::ai_level`, Zusammenhang mit den Langnamen belegt, Bedeutung vermutet), Zahlen eigene Regel:

| Stufe | Langname | Abwehr | Pause | Rückzug unter |
|---|---|---|---|---|
| 0 | bezerk | 0 % | 4 Takte | nie |
| 1 | heroic | 15 % | 8 | nie |
| 2 | grunt | 10 % | 12 | 20 % HP |
| 3 | devious | 35 % | 14 | 30 % HP |
| 4 | cowardly | 25 % | 20 | 50 % HP |

Weitere eigene Regeln: ein angehaltener Feind wacht auf, wenn er getroffen wird (außer im Übungskampf und mit festem Ziel); eine kämpfende KI-Figur weicht bis auf 70 % der Summe beider Körperradien von ihrem Ziel zurück (sonst gibt es keine Kollision zwischen Figuren); Tiere und Ungeheuer mit eigenen Angriffen bekommen keine allgemeinen Menschenanimationen für Treffer, Tod, Ausweichen und Schild (am Bild verbiegen sie das Skelett), ohne eigene Todesanimation verschwinden sie nach der Liegezeit.

Belegt im Test: ein Grunt in 700 Einheiten bemerkt David, nähert sich und schlägt nach 36 Takten zu (`combat_enemy_ai`); Jug greift einen Grunt von selbst an, der Grunt fällt ohne Zutun des Spielers (`combat_companion`). Figuren weichen einander nicht aus (offen: Abstand zwischen Figuren).

## Tod

- Gegner: Todesanimation (Platz 38, Großvater `diedrop`, sonst 85 oder 23) bleibt auf dem letzten Bild (`Actor::hold`), die Figur zählt sofort nicht mehr (`get_num_of_enemies`, `is_char_handle_in_level`, `get_char_handle`) und verschwindet 2 s nach der Animation (eigene Wahl; ob das Original Leichen liegen lässt, ist offen).
- Räume: belegt ist nur, dass die Skripte selbst zählen und Ausgänge öffnen. davhouse act2 setzt nach dem Tod beider Grunts `room_state` 3 und `door_restriction_p` von {0, 1} auf {1}: Ausgang 0 (nach `verdante/barabott`) öffnet sich, Ausgang 1 (gorgback) bleibt gesperrt. Andere Räume prüfen `get_num_of_enemies() == 0` (aftsquar, atro4) oder setzen `is_room_cleared` selbst (atro1, arches: 171 Dateien lesen es). Die Engine setzt `is_room_cleared` nicht selbst.
- Held: Todesanimation, `CombatSystem::on_hero_died`; war er primär, wird der nächste lebende Held primär (eigene Wahl). Alle Helden tot: `on_party_dead` und `party_dead()`. Die Rückrufe schreiben ins Log (`app/game_combat.cpp`); der Spielablauf (`app/game_shell`) fragt `GameView::party_dead()` und geht über `ShellFlow::party_defeated` nach Game Over (Laden, Hauptmenü, Beenden), 40 Takte nach dem Tod des letzten Helden, damit die Todesanimation zu sehen ist (eigene Wahl). `-game` läuft weiter.
- Ein Weg für alle: Hieb, Geschoss, Zauber (`game/damage.h`) und Lebenspunkte, die ein Skript oder ein Gegenstand auf 0 setzt, enden in `CombatSystem::kill` (Abschnitt "Schaden und Heilung").

## Töne

Welche Datei das Original spielt, steht in keinem Skript (vermutet nach Dateinamen unter `sound/`): Schwerthieb `swrdatt1` bis 3 (ohne Waffe `pwoosh1`), Treffer `swrdhit1` bis 3 und die Stimme des Getroffenen (`davehit1` bis 5, `granhit1` bis 4, `sgrdhit1` bis 3, `imphit`, `golhit`, ...; sonst `hitflesh`), Schild `swrdblk1` bis 4, Ausweichen `whoosh2`, Tod `dvduh`, `granuh`, `sgrddie`, `impdie`, ... (sonst `humandie`), Bogen `bow`, Pfeiltreffer `arrflesh`. Tabelle in `engine/game/combat_sounds.cpp`. Die Wahl unter mehreren Dateien hängt nur von Takt und Figur ab.

## Steuerung

### Klassisch (Handbuch S. 6, 7)

| Eingabe | Befehl |
|---|---|
| Strg plus Klick | schneller Hieb (mit Fernwaffe: Schuss) |
| Strg, linke Taste halten, Maus nach links/rechts | Schwung links/rechts |
| ... Maus nach vorn (Bildschirm oben) / hinten | Ausfall / Rückhand |
| Strg, linke Taste lange halten | Spezialangriff (braucht einen ausgerüsteten Spezialangriff, Gegenstände-Baustein) |
| Strg plus rechte Taste tippen / halten | Ausweichen / Schild (je Takt, solange gehalten) |
| Umschalt statt Strg | dasselbe mit größerer Zielfläche um den Gegner |

Zahlen (eigene Wahl, das Handbuch nennt keine): Schwung ab 24 Pixel Mausweg, Spezial ab 0,6 s, Tippen bis 0,25 s, Zielfläche Umriss + 6 Pixel, mit Umschalt + 28. Mit Strg oder Umschalt über einem Gegner zeigt der Zeiger das Schwert (Bild 12 von `mouse.spr`). Der Umriss eines Gegners ist das Rechteck aus Fuß- und Kopfpunkt (Breite 60 % der Höhe). Test `combat_input_classic`.

### Modern (Meilenstein 9, erste Fassung)

`silver.exe -game -controls modern`, im Spielablauf `steuerung=modern` in silver.ini. W/A/S/D bewegt relativ zur Raumkamera (Achsen `right` und `forward` aus PAK-Abschnitt 5 in die Bodenebene gelegt, `Command::MoveDir`, Gleiten über `NavMesh::slide`), Umschalt rennt; Hineinlaufen in eine Ausgangsschwelle (90 Einheiten) geht hinaus. Aktionstasten mit automatischem Ziel (nächster Feind im Kegel ±70 Grad bis 700, T wechselt): J Schlag, U Schwung links, O Schwung rechts, I Ausfall, K Rückhand, L Spezial, Leertaste Ausweichen, E halten Schild, F Fernkampf. Maus und Tasten des klassischen Schemas bleiben nutzbar. Belegung eigene Wahl, frei änderbar erst mit dem Optionsmenü (Meilenstein 9). Test `combat_input_modern`: W bewegt David im Bild nach oben, J trifft den Grunt im Blickkegel.

### Eingabesystem

davhouse setzt `set_input_system(1)` genau dann, wenn der Spieler handeln soll, und 2 in Zwischenszenen. Ob 2 die Eingabe im Original sperrt, ist offen; der Kern sperrt nicht (`GameSession::input_system()` zum Lesen). Test-Spieler und Autopilot greifen bei 2 nicht an.

## Übungskampf in verdante/davhouse

Belegt im Test `combat_training_davhouse` (deterministisch, zwei Läufe gleich): neues Spiel, act1 (Großvater: "geh ins Haus und hol dein Schwert", `s_dvdhur`), David geht ins Haus (Ausgang 2) und zurück, davhouse steht auf `room_state` 2. Der Test-Spieler antwortet auf jeden Hinweis mit der verlangten Aktion; das Skript lobt alle sechs Übungen (`E_DvdWel`, `L_DvdWel`, `R_DvdWel`, `S_DvdWel`, `T_DvdWel`, `D_DvdWel`), startet den Übungskampf (`S_DvdPra`, `char_attack(Großvater, David)`), beendet ihn nach fünf Treffern zusammen (`N_DvdJen`: David führt), Jennifer geht Wäsche waschen, Fuge erscheint (`grafug`) und nimmt Jennifer mit, zwei Grunts bleiben und greifen an. David und der Großvater (jetzt Verbündeter mit KI) erschlagen sie; das Skript setzt `room_state` 3 und öffnet Ausgang 0. Nach 2.665 Takten (rund 2:13 min) ist das Skriptende erreicht, David überlebt, genau zwei Figuren sterben.

Seit der Zusammenführung laufen die Dialoge echt (`DialogRunner`: Zeilen mit Sprachdauer, BREAKn, Eingabesystem 4 sperrt die Handlungen des Spielers). Der Test-Spieler klickt jede Zeile nach 10 Takten weiter (`Command::DialogNext`, eigene Wahl wie ein lesender Spieler), beantwortet Fragen mit Ja und handelt erst, wenn kein Dialog die Eingabe sperrt; Ereignisnamen kommen in der Schreibung der ENG (`S_DVDHUR`, `SYSTEM`), verglichen wird ohne Groß-/Kleinschreibung. Ergebnis (Test, deterministisch): alle sechs Übungen gelobt, Übungskampf mit `N_DvdJen` beendet (je 8 Treffer am Großvater und an David), `grafug`, genau zwei Tote, `room_state` 3 nach 3.018 Takten (vorher mit sofort beendeten Dialogen 2.665), Ausgang 0 offen. Ohne Gegenstände-Baustein gilt das Kurzschwert als ausgerüstet (`fn_84`, Rückfall für 174). Vermutet bleiben `fn_25` (zum Großvater laufen) und `fn_92` (Animation beendet).

Ohne Hand spielbar mit `silver.exe -game -combat-bot` oder im Spielablauf mit `silver.exe -shell -no-intro -combat-bot -input "wait,2;click,320,353;..."` (START im Hauptmenü): der Autopilot (`app/game_combat.cpp`) spielt wie der Test, klickt Dialogzeilen nach 30 Takten weiter und rüstet im Haus Schwert und Schild aus dem Rucksack aus.

## Schaden und Heilung (ein Weg mit der Magie)

Eine Quelle der Wahrheit für Leben und Tod (Zusammenführung 02.12.2026, eigene Regel, begründet: vorher führten Kampf und Magie getrennte Lebenspunkte und getrennte Tode, ein Zauberschaden wurde vom Kampf im nächsten Takt überschrieben):

- Lebenspunkte stehen in `Actor::hp`/`hp_max` (Kampf, Magie, Gegenstände, HUD lesen und schreiben dort). Für die Skripte gespiegelt im Objektfeld `character_stats_p` + 28. Der Kampf gleicht in jedem Takt ab: hat ein Skript das Feld seit dem letzten Abgleich gesetzt (`Fighter::hp_seen`, aftastep "gamevar HP = int 8"), gilt der Wert des Skripts, sonst gilt `Actor::hp`.
- Magie (Mana) führt `MagicSystem` allein in `Actor::mp`/`mp_max` (Kosten, Erholung `rules::magic_regen`); der Kampf hat keine eigene Magie mehr (vorher doppelte Erholung, Test `magic_cost`: 5 Punkte in 5 s).
- `apply_damage`/`apply_heal` (`game/damage.h`) gehen an `CombatSystem::take_damage`/`heal`. Ein Zaubertreffer zählt wie ein Hieb (`book_damage`): Merker `character_combat_p` + 60, Trefferzähler, Ereignis `Hit`, der Getroffene wird aufmerksam (`alarmed`, ein angehaltener Feind wacht auf, die KI nimmt den Zaubernden als Ziel), Trefferanimation, im Übungskampf ohne Verlust.
- Tod nur über `CombatSystem::kill` (Todesanimation, Liegezeit, Raum verlassen; Helden: nächster wird primär, alle tot: `party_dead`). Fallen die Lebenspunkte ohne Treffer auf 0 (Skript, Gegenstand), stirbt die Figur im nächsten Takt auf demselben Weg. `is_defeated` und `MagicSystem::defeated` lesen `Actor::dead`. Die eigene Todesanimation der Magie bleibt nur für Sessions mit fremdem `CombatSink`.

Folgen für die Tests: Erwartungen, die vorher auf Platzhalterwerten standen, folgen jetzt den echten Figurenwerten aus `engine/gamedata` (David HP 96, MAGIC 37); die Regeln selbst sind unverändert. `magic_area_hits_many` (3 von 4 Grunts getroffen, der außerhalb unversehrt, Besiegter verlässt den Raum), `magic_heal` (David 96 - 50 + 30 = 76) und `magic_cost` laufen wieder.

## Spielstand

Spielstand Version 5 (`engine/game/savegame.cpp`, `engine/game/combat_state.cpp`):

- Je Figur (`Actor`, mit den übrigen Figurenfeldern): `shield`, `shield_max`, `hold`, `dead`, `engaged`; `hp`, `hp_max`, `mp`, `mp_max` standen schon darin.
- Abschnitt Kampf (eigene Fassung 1): Zufall `rng_`, `party_dead_`, je Kämpfer `handle`, `enemy_type`, `prefix`, `ai_level`, `type`, `ai`, `alarmed`, `forced`, `target`, `weapon`, `shield`, `ranged`, `hp_seen`, `phase`, `phase_start`, `phase_frames`, `code`, `kind`, `hit_frame`, `hit_done`, `reach`, `arc_min`, `arc_max`, `victim`, `shield_until`, `next_think`, `cooldown_until`, `repath_at`, `retreat_until`, `dead_at`, `pending_action`, `pending_target`, `pending_until`, `hits_taken`, `hits_dealt`.
- Kampffassung 8 (Karte #3550): Zielpunkt laufender Schüsse (`has_aim`, `aim`) und die fliegenden Geschosse; ältere Fassungen bleiben lesbar.
- Nicht gespeichert: `Fighter::info` (aus der Figur bzw. dem Gegnertyp neu), `events_` (Protokoll für Tests und Darstellung, wirkt nicht auf den Ablauf), `default_weapons_` (Zwischenspeicher), die Rückrufe, `always_hit_` (Prüfhilfe). Die Objektfelder `character_stats_p` und `character_combat_p` stecken in den Spielvariablen.
- Kampffassungen 13 bis 16 (Karte #3583): Zustand von fplguebos, Schamane, Rattengott oder Tarasque und Feuerboss, 18 (Karte #3815): fyimpboss; die Tode liegender Golems und der Merker "liegt" stehen in den Spielvariablen.
- Ältere Stände (bis Version 4) bleiben lesbar: die Kämpfer werden aus den Figuren neu angelegt (Gegnertyp über die Kennung aus `chartemp.sct`), Lebenspunkte bleiben.

Belegt im Test `savegame_combat_midfight`: in gno/boilarea zwei Grunts mit KI, David schlägt zu; gespeichert in Takt 42, während ein Hieb läuft und ein Grunt verletzt ist; in eine andere Session geladen ist der Zustand gleich, und 600 Takte mit denselben Befehlen bleiben in jedem Takt gleich (beide Grunts gefallen, gleiche Lebenspunkte, gleiche Trefferzähler). `savegame_exact` und `savegame_magic_in_flight` laufen mit Version 5.

## Spielablauf (`GameView`)

Das echte Spiel (`-shell`, `app/game_shell.cpp` über `GameView` in `app/game_view.cpp`) hat jetzt dieselben Kampfteile wie `-game`: Lebensbalken über Gegnern (`draw_combat_overlay`), Schwertzeiger über Gegnern (`Hover::Kind::Enemy`), Steuerschema aus den Einstellungen (`steuerung=klassisch|modern` in silver.ini, `Settings::controls`, `docs/module-ablauf.md`; `-controls` überschreibt) mit `ClassicInput` oder `ModernInput` und passendem `MagicInput`, gehaltene Tasten (`InputFrame::key_down`) für W/A/S/D, Tod der Gruppe nach Game Over (siehe Tod), Autopilot mit `-combat-bot`.

## Bildbelege

Im Bilderordner der Karte (`kampf-*`, BMP und PNG), Entwicklungsrechner, 640 x 480, `-zoom` Ausschnitte vergrößert. davhouse: `silver.exe -game -mute -combat-bot -input "wait,32;shot,...;..."` (Takte wie angegeben); swamp7: `-game verdante/swamp7 -controls modern -input "...hold,s;wait,0.25;release,s;key,j;..."`.

| Datei | Inhalt |
|---|---|
| `kampf-uebung-grossvater` | Takt 640, davhouse act2: David führt nach dem Hinweis SYSTEM "attack" den schnellen Hieb aus, der Großvater sieht zu |
| `kampf-schlag-treffer`, `-zoom` | Takt 1134, Übungskampf: Davids Hieb trifft den Großvater (10 Schaden), Großvater in der Trefferanimation, Lebensbalken über ihm; Schwerter an Knoten 39 |
| `kampf-gegner-greift-an`, `-zoom` | Takt 1176, der Großvater (`char_attack`) holt zum Hieb auf David aus, zwei Takte vor dem Treffer |
| `kampf-grunts-grossvater-hilft`, `-zoom` | Takt 2640, nach Fuges Abgang: ein Grunt greift an, David und der Großvater (jetzt Verbündeter) kämpfen; Davids Balken im HUD rot |
| `kampf-ausgang-offen-barabott` | Takt 3040: nach dem Tod beider Grunts ist Ausgang 0 offen, David ist durch ihn nach verdante/barabott gegangen |
| `kampf-modern-swamp7`, `-treffer` | modernes Schema in verdante/swamp7: S bewegt David zu den angehaltenen Sumpfwesen, J schlägt das automatische Ziel (Schwertzeiger), das große Sumpfwesen wacht auf und wehrt sich; im zweiten Bild steht es vor David (Figuren verdecken einander, kein Abstand in der Tiefe) |
| `kampf-gegner-sichtbar-burntedg` | verdante/burntedg: die vier Gegner aus `create_enemy` (flatnose, flatnosr), in der dritten Runde noch unsichtbar, jetzt mit Figur |
| `integration-kampf-shell-vor-dem-angriff`, `integration-kampf-shell-grunt-faellt` | Spielablauf nach der Zusammenführung: `silver.exe -shell -no-intro -mute -combat-bot -input "wait,1;click,320,353;wait,1;click,320,353;wait,110;shot,..."`, echte Dialoge, Schwert und Schild aus dem Rucksack. Takt rund 3.660: nach Fuges Abgang (`grafug`) warten die Grunts links, David und der Großvater auf der Brücke, Lebensbalken über dem Großvater (im Übungskampf verletzt); Takt rund 3.740: ein Grunt fällt unter Davids Hieb, Lebensbalken über ihm und dem Großvater. Beide Grunts sterben in Takt 3.708 und 3.757 |

## Belegt, vermutet, offen

Belegt: Angriffscodes 28 bis 31 und 16/17 mit Plätzen und Übungen; der Übungskampf läuft mit echten Dialogen bis zum Skriptende; Spielstand mitten im Kampf ergibt denselben Ausgang; `fn_55`-Zustände 3, 24, 26; `character_combat_p` + 44 (letzter Angriff) und + 60 (getroffen); Figurnummer der Gegner = charstat + id; Gegner aus `chartemp.sct` sichtbar; `fn_84` in den Heldenskripten; der Übungskampf läuft mit diesen Bausteinen bis zu seinem Skriptende und öffnet Ausgang 0; Determinismus.

Vermutet: Trefferbild aus Wort 5 (Gegenprobe am Schwertknoten); Bedeutung der Typ-Bits; Rückhand = Drehhieb; Bedeutung von `fn_1`, `fn_2`, `fn_19`, `fn_25`, `fn_47`, `fn_92`, `fn_214`, `freeze_enemy`, `char_attack`; Trefferanimationen nach Richtung; Töne nach Dateinamen; Waffe an Knoten 39.

Eigene Regeln: Reichweiten und Winkel, alle Formeln aus `rules.h`, KI-Zahlen, Liegezeit, Gestenschwellen, moderne Belegung, ein Weg für Schaden und Tod (Zaubertreffer wie Hiebe), zerbrochener Schild verschwindet, 2 s bis Game Over.

Offen: Gruppe der Angriffstabelle je Waffe; Wörter 3, 7 bis 9 der Angriffssätze; `play_char_ai_script` und die KI-Tabellen der Gegner außer Schlüssel 7; Abstand zwischen Figuren; ob das Eingabesystem 2 die Eingabe sperrt; ob Leichen liegen bleiben; Spezialangriffe der Helden (Ausrüstung im Platz "Spezial", `ItemSystem`, noch nicht an den Kampf angebunden); Lauf auf dem XP-Testrechner (in der Werkstatt).

## Spezialangriffe, Munition und automatisches Feuern (Karte 3294)

- Spezialangriff (Handbuch S. 5 und 8): Taste `L` oder Strg plus Linksklick halten löst `Command::Action::Special` aus. `ItemSink::special_code` liefert den Angriffssatz des ausgerüsteten, voll geladenen Spezialgegenstands (24 bis 31, Bit 8 bis 15 in Wort 4 gibt die Nummer n, Code 0x30014 + n). Belegt über die Namen der Sätze in den Figurenskripten: 0x100 Netz des Todes gleich `flash`, 0x200 Sensenmann `fatal`, 0x400 Hackbeil `cutter`, 0x800 Sense `dethspin`, 0x1000 Falke `tumble`, 0x2000 Berserker `laters`, 0x4000 Hurrikan `2hurrica`, 0x8000 Armageddon `armaged`. Beim Start des Angriffs entlädt `special_fired` den Gegenstand (Ladung 0), er lädt sich wie bisher wieder auf. Test `items_special_attack`.
- Munition: ein Fernkampfschuss eines Helden kostet ein Stück der Gruppenmunition (`ItemSink::consume_shot`): Kurz- und Langbogen Pfeile, Feuerbogen Feuer, Messer, Äxte und Bomben je ihre Art, Schleuder und Glaive unbegrenzt (Zuordnung nach den Namen, vermutet). Ist sie leer, fällt der Schuss aus und der Held rüstet die nächste Fernwaffe mit Munition aus (Handbuch S. 5 "Auto Change Weapons"). Gegner schießen ohne Munition. Test `items_ranged_ammo`.
- F5 bis F8 (Handbuch S. 7): `Command::SetShots` setzt für die gewählten Helden 1, 3, 5 oder unbegrenzte Schüsse (`Fighter::auto_shots`). Ein Gefährte, den der Spieler nicht führt, feuert nur noch so viele Schüsse selbst und kämpft danach im Nahkampf; Vorgabe unbegrenzt (bisheriges Verhalten). Die Schüsse zählen nur beim automatischen Feuern der Gefährten, nicht beim Schuss des Spielers. Offen: Zauber zählen noch nicht mit (die Magie feuert nicht automatisch), die Zahl oben links an der Waffe im Inventar (Handbuch S. 7) fehlt. Test `items_auto_shots_keys`.
- Mehrere Helden mit demselben Spezialangriff (Handbuch S. 8): ein Stück je Held bleibt eigene Regel.

## Endkämpfe (Karte 3293)

Thronsaal (palace/s_throne Zustand 3), palace/nether und das Finale laufen allein über die Raumskripte bis `end_game`. Belegt im Test `story_final_battles`: David startet allein, schlägt zu, solange der Spieler führt, sonst greift der Test nicht ein. `story_boss_dragade` prüft den Auftritt in spires/window.

Belegt an der Exe (GOG 1.23):

- Die Gegner-KI ruht in Zwischenszene und Dialog (Eingabesystem 2 und 4): Abfrage `0x4983d0`, KI-Funktionen `0x45fe60` und `0x456e60`. Die beiden KI-Funktionen ruhen auch beim Eingabesystem 0; das ist hier nicht nachgebaut. Vorgegebene Angriffe (`char_attack`) laufen weiter (eigene Wahl). Ohne diese Pause erschlug die Kugel in s_throne David, während er per Skript an seinen Platz lief.
- Jeder Endgegner hat eine eigene KI-Funktion (Tabelle `0x6b6e50`, Index = erster Wert des KI-Teils in `chartemp.sct`: 16 dragade, 19 apocalypse). Die Skripte geben ihn mit `fn_2` frei und warten auf das Eingabesystem 1; diesen Wechsel macht die KI nach ihrem Auftritt (apocalypse `0x4556e0`: `resume_conversation`, warten bis kein Dialog läuft, `set_input_system(1)`; dragade `0x4533a0`). Umsetzung `game/combat_boss.cpp`.
- 109 `get_dialog_answer` (`0x49e980`) liefert ohne Dialog 0, vorher die letzte BREAK-Nummer (s_throne hing in den Schritten 7, 19 und 60).
- 138 und 299 (`0x49f0c0`, `0x4a2a50`, Prüfung `0x495290`) sind eine Schwelle aus zwei Punkten, kein Quader. Beide gelten in jedem Raum (138: 96 Aufrufe in 71 Skriptdateien). Belegt ist: die Tür-Szene in gno/boilarea hing an den fehlenden Laufgruppen (unten, Test `game_group_walk`). 139 (`0x49f1b0`): kein Held mehr unterwegs.
- 43 `char_walk_to_door` (`0x49cc20`) geht zu Punkt B des Türsatzes (jenseits der Schwelle), ohne den Raum zu verlassen.
- 51, 68, 221 (`0x4cc9e0`, `0x4cca20`, `0x4cd4f0`): Gefährten merken, Liste leeren, wieder holen; `remove_char` (`0x49fa40`) entfernt auch Gefährten.

Auftritte und zweites Leben (Karte 3479, `game/combat_boss.cpp`, je Auftritt eine Liste von Schritten):

- Die Endgegner-KI ist Modul 2 der Figur: `fn_1` nimmt eine Maske der 14 Module (`0x450c70`, `0x450db0`), `fn_1(x, 4)` hält sie an, `fn_2` gibt sie frei. Belegt an der Exe; für gewöhnliche Gegner wertet die Engine weiter nur -1 aus.
- apocalypse (`0x4556e0`), belegt: Abheben, Flugpunkte `0x6b8040`, Landung, `resume_conversation`, nach dem Dialog `set_input_system(1)`, dann `0x6b8178` und `0x6b82fc` zum Boden. Erster Tod (Rückruf `0x456b60`): 1 Lebenspunkt, Todesbild, Flug nach `0x6b82d8`, 90 Takte; erst der zweite Tod zählt (Kampfzustand 2 im Spielstand). Test `combat_apocalypse_second_life`.
- dragade (`0x4533a0`), belegt: 1200 über seinem Platz, 600 Takte je 2 herab, Landung, nach dem Dialog Eingabe 2, Feuer, Abheben, Feueratem auf fjag (Figurnummer 0x2f0000), Eingabe 1. `get_char_state_value` meldet die Zustände 1, 2, 6, 3, 4, 7, 8; spires/window wartet auf 4. Test `combat_dragade_descends`, dazu `story_boss_dragade`.
- Animationsplätze (belegt an den Figurenskripten): 38 Tod, 57 Abheben, 58 Landen, 59 Feuer, 131 Feuer aus der Luft; beim Fliegen steht apocalypse im Bild apocfly (`0x6b7f80`).

Vermutet oder vereinfacht: Fluggeschwindigkeit 32 je Takt (der Wert steht in den Bahnen, die Einheit ist angenommen); während eines Auftritts ist der Endgegner unverwundbar (die Exe setzt das Merkbit 0x8000000 nur in Teilen davon); der Feueratem tötet fjag ohne Geschoss. Eine mit `create_char` oder `create_enemy` angelegte Figur mit Vorsilbe `h` tritt der Gruppe bei (s_throne holt Sekune).

Dazu die Skriptfunktionen des Finales:

- 141 (`0x50e800`): Aussehen einer anderen Figurenart bei gleichen Werten, David als nemdave. Die Engine tauscht nur das Modell (nemdave hat dieselben allgemeinen Animationen). Test `items_nemesis_identity`.
- 142 (`0x4f39a0`): entfernt alles aus dem gemeinsamen Inventargitter `0x7f2230`. Dass dieses Gitter der Rucksack der Gruppe ist, ist erschlossen (`0x4ccab0` sichert für dessen Träger keine Gegenstände). Die Engine leert alle Heldenrucksäcke, auch die zurückgestellter Gefährten; Gold und Pfeile bleiben.
- 209 (`0x478630`): 1, wenn ein Geschoss jenseits der Schwelle ist (Prüfung wie 138); palace/s_throne lässt Silver so ausweichen, viele Räume nutzen es neben 138 als Auslöser. Zauber und Pfeile zählen.
- 287, 288 (`0x501b60`, `0x501bf0`): Kamerafahrt zu einer Lage bzw. hinter einer Figur her, Höchsttempo in 16.16 Pixeln je Takt, Ende im mittleren Fenster von 240 Pixeln. Ohne die Beschleunigung des Originals. Test `combat_projectile_line_and_pan`.

Ebenfalls offen: die Kamera, die apocalypse beim zweiten Flug folgt. Was dragade nach dem Auftritt tut, steht unten ("dragade im Flug").

### apocalypse in der Luft (Karte 3583)

Umsetzung `engine/game/combat_apoc.cpp`, Zustandsnummern der Exe. Belegt an `0x4556e0` und `chars/fxscrdef.sct`:

- 200 Takte am Boden, dann Abheben und eine Salve: Abstände 5, 10, 8, 15 / 4, 15, 12, 7 / 3, 10, 10, 15 Takte (`0x6b8320`, reihum), je ein Schlag auf Davids Platz, der 60 Takte später fällt (Effekt `misc` 17, `damage.sct` Satz 53).
- Flug zu einem der drei Punkte (1300, -200, -170), (0, -200, -170), (-900, -200, -170), zwei Geschosse der Art 48 aus den Händen (Animation 59, Bild 33 und 53; Feuer, Satz 1, Tempo 35, verfolgend).
- Beim ersten, dritten, ... Mal danach Landung an einem von sieben Plätzen (`0x6b82bc`), sonst ein weiterer Flug und dreimal das Loch, das David am nächsten ist (`0x6b835c`; Effekt `misc` 19: acht Geschosse der Art 47, Satz 54), dann Landung.
- Ein Treffer bricht die laufende Angriffsart ab.
- Nach dem zweiten Leben bleibt er in der Luft und schießt ohne Pause weiter.

Vermutet oder vereinfacht: im Kampf am Boden führt ihn die KI der Engine; das Loch ist eine einzige Fläche mit Satz 54 statt der acht Geschosse; Schläge und Loch treffen nur die Heldenliste; Hände 80 neben ihm auf halber Höhe; Drehen sofort.

Nicht gebaut: der Bodenschlag (Zustand 0xd, Effekt `misc` 20, Satz 56; sein Auslöser, Figurenzustand 0x22, ist offen), die Bilder der Löcher und Schläge, der Todesablauf 0x1b bis 0x1d. Spielstand: Kampfzustand 12. Test `combat_apocalypse_air`.

### dragade im Flug (Karte 3583)

Umsetzung `engine/game/combat_dragade.cpp`, Zustandsnummern der Exe (Funktion `0x4533a0`, Sprungtabelle `0x45446c` mit 31 Zuständen, `get_char_state_value` meldet sie). Belegt an der Exe und an den Daten:

- Nach dem Auftritt (Zustand 8, Eingabe 1) wartet er in Zustand 24 gut 200 Takte, dann gilt Zustand 5. Er schwebt (Stehbild `dracofly`, Pfad `0x6b7e8c`) und kennt vier Sitzplätze (`0x6b7e5c`): (-10685, 601, 2784), (-10030, 601, 989), (-10185, 601, 4470), (-8913, 601, 2779); der erste ist sein Platz in spires/window. Der vierte ist nie Ziel.
- Zustand 5: nach 60 Takten wählt er den Sitz allein aus den ganzzahligen Abständen zu den vier Sitzen (nicht nach David): ist Sitz 0 der nächste, fliegt er zu dem von Sitz 1 und 2, der weiter weg liegt; ist 1 der nächste, zu 2; ist 2 der nächste, zu 1; sonst zu 0. Liegt das Ziel höchstens 300 entfernt, bleibt er und zielt gleich (Zustand 9). Im Spiel pendelt er so zwischen den Sitzen 1 und 2.
- 13: Drehen zum Ziel, 4 Grad je Takt, genau ab 2 Grad (die Exe rechnet in 1/256 Grad: `0x400`, `0x200`, `0x16800`). 14: Sturzflug, Animation 88 (`drgswoop`) oder zwischen den Sitzen 1 und 2 (der Zielsitz hat Abstand unter 300 zum anderen) Animation 143 (`drgswoo2`), beide 65 Bilder. Die Bewegung kommt aus der Lagespur des Knotens 0 (erschlossen: kein Zustand schreibt die Lage, und die Strecken passen): 30,32 und 55,24 je Bild, zusammen etwa 1940 und 3535; die Sitze liegen 1911 (0 nach 1), 1759 (0 nach 2) und 3484 (1 nach 2) auseinander. 29 und 30 enden bei Bild 27 bzw. 11, 15 wartet das Ende der Animation ab und zählt einen Flug mehr.
- 9 und 10: Zielen auf David, 2 Grad je Takt, fertig unter 4 Grad. Ist der Flugzähler genau 6 und David höchstens 500 entfernt (`0x49f860`: Kugel um den Punkt mit seiner Höhe), folgt der Schlag, sonst Animation 131 (`drfirair`). 11: bei Bild 32 schießt er aus dem Knoten 8 eine Kugel der Geschossart 45 (Satz 52 in `damage.sct`: Säure, Grundwert Geschoss 20 und Fläche 6, Tempo 35; der Aufruf `0x473ea0` trägt 45 Grad und die Liste 3, gelesen als Zielwahl im Kegel, Deutung vermutet). 12: nach dem Ende wartet er 60 Takte (Zähler) und fliegt weiter.
- Treffer (`0x454750`, nur in den Zuständen 10 bis 13): ändert sich sein Zähler (Objekt + 0x3c) bei gesetztem Merker 0x10 (Objekt + 0x138), löst das nur aus, wenn die Sperre von 500 Takten abgelaufen ist; dann Animation 21 (`drhitair`), Zustand 23 und der Schlag. In allen anderen Zuständen zuckt er nicht.
- Schlag (25 bis 28): Animation 64 (`dragslam`, 106 Bilder), bei Bild 69 der Effekt `misc` 29 (`[0x6dacfc] + 0x74`) in der Mitte der Knoten 34 und 38: Säure, Satz 64 (Grundwert Fläche 45, Wörter 5 und 6: 150 und 900), dann Stehbild `dracob` (`0x6b7ea4`), Abheben (Animation 57, Stehbild `dracofly`) und zurück zu 5. In diesen Zuständen zieht er sich (gelesen an `0x453421` und `0x4546c0`) mit höchstens 5 je Takt und Achse zum nächsten der drei ersten Sitze.
- Tod (Rückruf `0x454540`): Zustände 16 bis 22, Landung (Animation 58), Todesanimation 38, ein Effekt aus `[0x6dacf8] + 0x20`, zuletzt ein Aufruf von `0x48b370` (Deutung als Entfernen vermutet).

Vermutet oder vereinfacht: Der Sturzflug folgt der Wurzelbewegung der Animation, hält aber am Sitz an (die Strecke ist etwas länger als der Abstand); die Wartebedingung in 14 (die Exe läuft nur in den ersten 17 Bildern der Schwebeanimation weiter) fehlt. Die Kugel fliegt gerade auf Davids Brust, aus zwei Dritteln der Körperhöhe statt aus dem Knoten 8, Säure mit dem Bild der Säurekugel. Der Schlag ist ein Rechteck vor ihm (150 zu jeder Seite, 900 lang, nur die Heldenliste), die Deutung der Wörter 5 und 6 und des Einschlagpunkts ist offen; der Satz hat das Element Säure. Die Streuung des Schlags kommt aus dem Takt, nicht aus dem Würfel des Kampfs (eigene Wahl): ein Wurf mehr verschiebt jeden späteren Kampf des Durchspiel-Laufs (docs/durchspielen.md). Im Spielstand gilt Kampfzustand 17 (ältere Stände bleiben lesbar), die Sperre läuft mit.

Nicht gebaut: das Verschieben zum Sitz in den Schlagzuständen (ohne Lagespur der Animation steht er ohnehin still), die Merkbits `0x200000` an der Figur (Zustand 9 bis 14) und `0x800000` am Objekt, ein Gegenstand der Nummer `0x53`, den `0x454680` bei einem Treffer erzeugt (höchstens vier, nur solange `+0x1bc` gesetzt ist; Deutung offen), und der Todesablauf 16 bis 22 (die Engine spielt die Todesanimation 38 gleich). Tests `combat_dragade_air` und `combat_dragade_hit`.

## Feuerdämon (Karte 3502)

gno/screen6 legt `fdemonb` an, gibt ihm mit 83 das Verhalten 2 und ruft nach dem Felssturz 301. Umsetzung `engine/game/combat_demon.cpp`.

Belegt an der Exe (GOG 1.23, KI-Funktion `0x457970`, 301 = `0x458990`):

- Platz (545, 640, 7725) bei `0x6b845c`, er kehrt mit 6 je Takt dorthin zurück (`0x4585f0`). Bis 301 ist seine Farbe 0, danach blendet er 125 Takte ein.
- Folge bei `0x6b8470`: 1, 2, 1, 2, 1, 2, 1, 1, 3, 1, 3, 1, 1, 2, 2, 3. Zwischen zwei Handlungen 10 bis 51 Takte.
- 1: Animation 58 (`dbfire`), bei Bild 40 ein Feuerball, der David verfolgt (Geschossart 6, Schadenssatz 46: Grundwert 50).
- 2 und 3: nur bei weniger als drei Gegnern Animation 39 (`dbsumn`), bei Bild 29 ein Portal an dem der 13 Plätze `0x6b84c8`, der David am nächsten, aber weiter als 100 ist; 80 Takte später `fimp` (Vorlage 100) oder `fwingimp` (105). Danach 74 (`dbphew`). Sonst ein Feuerball, und die Folge bleibt stehen.
- Treffer: Animation 57 (`dblaugh`), dann zweimal 59 (`dbrapid`) mit je einem geraden Feuerball bei Bild 18 und 25 (Geschossart 10, Schadenssatz 0: Grundwert 24). Ein Treffer beim Lachen oder nach dem Rufen macht ihn 60 Takte wehrlos, danach eine Salve.
- Tempo der Feuerbälle 25 je Takt.

Vermutet oder eigene Regel: unverwundbar und unsichtbar bis zum Ende der 125 Takte (sichtbar ab 301, der Rasterer kennt keine Durchsicht); Treffer wirken auch während des Lachens; Lage der Hände 200 über und 80 neben ihm; die Werte des Dämons sind die aus `charstat.sct` (Stufe 3, WISDOM 9; ob die Exe sie beim Anlegen ändert, ist nicht geprüft), damit nimmt ein verfolgender Feuerball (Satz 46) 8 bis 10 und ein gerader (Satz 0) 4 Lebenspunkte; gerade Feuerbälle enden dort, wo David beim Abschuss stand; Aussehen von Portal und Geschossen (Feuerkugel der Magie).

Nicht gebaut: die Abwehr 106 (`dbdefend`), die ein Geschoss der Art 7 im Umkreis von 600 auslöst (Art 7 verschießt der aufgeladene Eisstab, `0x481400`; diesen Angriff hat die Engine nicht), und die Dauertöne.

Angriffsklick: schwebt das Ziel (der Boden darunter liegt mehr als 100 tiefer) und führt die gerade Linie zu keinem Platz in Reichweite, sucht `CombatSystem::approach` rundum den Platz mit dem kürzesten Weg (eigene Regel).

Tests `combat_fire_demon`, `combat_attack_around_basin`. Spielstand Version 16 (Kampfzustand 6, Magie 2). Bilder im Ordner der Karte (`daemon-*`).

## Springende Gegner, Art 14 (Karte 3583)

Betrachter (`fbeholdp`), die Flayer, `ffuge`, `fdedqueen` und `fsilver` haben die KI-Art 14 (`chartemp.sct`). Umsetzung `engine/game/combat_teleport.cpp`. Sie ersetzt die eigene KI nicht: die Figur kämpft wie sonst und springt dazwischen.

Belegt an der Exe (GOG 1.23, KI-Funktion `0x469ea0`):

- 262 `set_char_state_param` (`0x4522f0`) schreibt Feld, Wert in den Block eines Moduls. Modul 2, Feld 1 ist die Liste der Sprungplätze, Feld 3 ihre Anzahl. Ohne Liste bleibt die Funktion im Wartezustand 1.
- **Silver springt nicht über diese Funktion**: `palace/s_throne` setzt für ihn keine Liste. Seine Sprünge macht Skript 19 des Raums selbst (209, 246, 267).
- Werte aus der Vorlage (`0x452470`): 6 Abstand, 7 Wahrscheinlichkeit in Prozent, 9 Pause zwischen zwei Prüfungen, 11 = 1 mit Animation. Flayer: 1000, 50 %, 50 Takte; `ffuge` 1000, 40 %, 2000; `fdedqueen` 1000, 40 %, 300.
- Erste Prüfung 60 Takte nach dem ersten Ziel. Ist es näher als der Abstand oder fliegt ein Geschoss auf die Figur zu (`0x489a90`, höchstens 10 Grad daneben), springt sie mit der Wahrscheinlichkeit, wenn sie das Ziel vor sich hat (`0x451c70`, Skalarprodukt über 0,707), sonst dreht sie sich erst hin.
- Sprung: übrige Module aus, Merker `0x8800000` (bei `0x800000` kehrt die Schadensfunktion `0x4bb3a0` sofort zurück: unverwundbar), Animation 142, versetzt, Animation 141. Platz ist der, dessen nächster Held am weitesten weg ist (`0x46a550`). Die nächste Prüfung folgt 80 Takte später.

Abweichungen: die Exe zählt jede Pause einen Takt länger, hier springt die Figur je einen Takt früher; in Zwischenszene und Dialog wird nicht gesprungen (eigene Wahl wie bei der übrigen KI).

Vermutet oder vereinfacht: der Abstand ist der zwischen den Figuren im Raum; die Liste `0x7f0510` sind die Helden (erschlossen); nur Geschosse der Helden zählen; die Exe wartet auch auf das Ende ihres Effekts (Länge nicht ermittelt), hier zählt die Animation, ohne Animation (Betrachter) 20 Takte je Hälfte. Offen: die Effekte der Felder 4 und 5; ob die Menschenanimationen an allen diesen Figuren richtig aussehen (nicht am Bild geprüft).

Spielstand: Kampfzustand 9 (Plätze und Zustand), ältere Stände bleiben lesbar. Test `combat_teleporting_flayer` (`palace/s_room_1`).

## Rend, Art 18 (Karte 3583)

`lmetalon/blacjohn` legt `frend` (chartemp 121) an, ohne Skriptfreigabe. Umsetzung `engine/game/combat_rend.cpp`, die Zustandsnummern sind die der Exe (101 mit Feld 2 liefert sie).

Belegt an der Exe (GOG 1.23, KI-Funktion `0x464c90`):

- Auftritt: Masken setzen, Eingabesystem 2, 240 Takte warten, nach (-4946, -436, -883) gehen (`0x6b8850`), Eingabesystem 1, Animation 129, 360 Takte warten.
- Masken: Blitz (0x8008) heilt, alles andere zählt 0,22. Betäubt: alles außer 0x8008 mal 1,81, nichts gedämpft.
- Wahl: Ziel nicht vor ihm: drehen. Bis 1000 Nahkampf, bis er wieder weiter weg ist. Bis 2200 bei einem Wurf von 1 aus 0 bis 2 spucken, sonst Ansturm. Weiter weg spucken, ohne Vorrat näher gehen.
- Spucken: Animation 104, bei Bild 29 Geschossart 16 (Blitz, Tempo 30, Satz 6 in `damage.sct`). Drei Spucker, 300 Takte später entweder drei Mondminen oder (bei mehr als drei Minen im Raum) wieder drei Spucker, dann abwechselnd.
- Ansturm: Animation 103, dabei dreht er ein Grad je Takt, unter halbem Leben bricht er sie bei Bild 90 ab. Ist die Strecke in Körperbreite frei (`0x466040`): Animation 101, dann 102, alle 10 Takte 1/16 schneller bis zur Höchstzahl. Sonst geht er zu einem der acht Plätze `0x6b8860`, von dem aus ein Held frei zu sehen ist.
- Wer ihm im Weg steht (`0x4662b0`), wird umgerissen und nimmt 100, je eigener Stufe um ein Fünftel gewachsen, davon 80 % fest plus bis 40 % gewürfelt.
- Gegen den Rand: Höchsttempo + 1/4 (bis 2), Animation 64, dann Animation 19 für 90 mal Höchsttempo Takte (112, 135, 157, 180). Ein Treffer, der ihn zucken lässt, beendet das früher.
- Er zuckt nur betäubt, und nur auf Hiebe mit Code unter 20 (Drehhiebe, nicht der schnelle Hieb) oder Geschosse und Zauber.
- Mondminen (chartemp 212): der Spucker erzeugt sie, wo er den Boden trifft, 300 um den Helden (`0x4b2db0`, `0x4739b0`). Sie schweben mit (1 - Rends Leben) mal 26 plus 10 je Takt auf ihr Ziel zu (`0x4667a0`, `0x462a10`). Stirbt eine, explodiert sie (`0x47b310`): Fläche mit `damage.sct` Satz 44 (Effekt `area_earth` 5).

Vermutet, vereinfacht oder eigene Regel: im Nahkampf kämpft er mit der KI der Engine; "Boden frei" und "gegen den Rand" prüft die Engine mit ihrem eigenen Boden; das Tempo des Ansturms ist der Weg der Animation 102 je Bild; er dreht sich ohne Animation; Abschuss auf zwei Dritteln der Körperhöhe; der Spucker fliegt wie die Feuerbälle der Engine; die Mine erscheint nach der Flugzeit und bleibt 60 vor dem Helden stehen; ihre Fläche trifft nur die Gruppe, sofort und mit dem größeren Radius des Satzes; alle Würfe aus dem Generator der Engine.

Offen: wann eine Mine von selbst zündet (gelesen ist nur die Explosion beim Tod, kein Auslöser bei Berührung); der Rückweg, wenn er auf eine andere Höhe gerät (Zustand 0x13); der erzwungene Spucker nach 120 Takten Zucken (hier unerreichbar, weil er außerhalb der Betäubung nicht zuckt); Erschütterungen, Staub, Sterne über dem Betäubten und die Töne.

Spielstand: Kampfzustand 10, ältere Stände bleiben lesbar. Test `combat_rend`.

## Eisdrache, Art 11 (Karte 3583)

Der Auftritt steht oben. Der Kampf danach: `engine/game/combat_drake.cpp`, Zustandsnummern der Exe.

Belegt an der Exe (GOG 1.23, `0x4589c0`):

- Masken: immun gegen alles außer 0x40001 (Feuer), dieses Übrige zählt 0,22, Eis heilt.
- Im Auftritt vereisen die Gefährten (Takt 70 und 90 des letzten Abschnitts, `0x48cf20`): sie handeln nicht, nehmen keinen Schaden und bleiben so, bis er tot ist.
- Schleife: drei verfolgende Eisgeschosse (Animation 82, Bild 43, 74, 105, Geschossart 19, Satz 3), Sprühatem (Animation 14 mit halbem Tempo, 25 Geschosse der Art 20, Satz 4), dann 600 Takte offen: Klingen wirken, nichts ist gedämpft. Flug mit drei Geschossen, Landung, offen für Feuer (1,81), ein großes Geschoss (Art 21, Satz 5), zweiter Flug, 150 Takte Pause, von vorn.
- Ein Treffer, auch ein wirkungsloser, schließt das offene Fenster; nach dem ersten bleiben noch 90 Takte.
- Ist David nach den Geschossen oder dem Fenster näher als 1200, hebt der Drache ab und lässt nach 50, dann alle 200 Takte Eis zwischen beiden niedergehen (Fläche, Satz 20), bis David wieder weg ist.
- Satz 20 hat Merker 8: er vereist, wenn die Gruppe mehr als einen Helden hat (`0x4bb3a0`).

Vermutet, vereinfacht oder eigene Regel: Flüge sind nur Animationen und Stehbilder, er bleibt an seinem Platz (in der Exe trägt der Animationsweg die Figur, die Engine bewegt Figuren nicht mit); Drehen ohne Animation; Abschuss auf zwei Dritteln der Körperhöhe; der Sprühatem läuft mit vollem Animationstempo, die Abschusstakte sind die der Exe; die Fläche trifft nur die Heldenliste; der geführte Held vereist 150 Takte.

Nicht gebaut: die Reaktionen der Helden im Auftritt, der Eisregen beim Brüllen (Effekt `area_ice` 0, Satz 68 ohne Schaden), die Fläche des großen Geschosses (Satz 5, 30), die Kugel `borb` (Gegenstand 83), die beim Treffer im Fenster herabfällt, Sterne und Töne. Offen: die Figur 0xc60000, die der Drache statt David angreift, wenn sie im Raum ist.

Durchspiel-Route 16_palast: ein Feuerzauber, weil Klingen nur im Fenster wirken und das Fenster nur bei Abstand kommt. Spielstand: Kampfzustand 11. Test `combat_ice_dragon`.

## fplguebos, Art 12 (Karte 3583)

haven/pathend legt ihn mit 151 an (Typ 83) und gibt ihm mit 262 an das Verhaltensmodul 2 drei Wellenprogramme (Felder 0 bis 2) und 31 Sprungplätze (Felder 5 und 6). Umsetzung `engine/game/combat_plague.cpp`, Test `combat_plague_boss`.

Belegt an der Exe (KI-Funktion `0x4644d0`, Modul 3 = `0x466eb0`) und an den Raumdaten:

- Jede Welle ist ein Feindgenerator (2, dann 3, dann 4 `fplguemen`), die Figur spielt dazu Animation 91. Modul 3 ruht erst, wenn alle Männer erschienen und tot sind (`0x4c67d0`, Zustand 5).
- Kommt ihm ein Held näher als 850 oder fliegt ein Geschoss auf ihn zu, ruft er die nächste Welle, wenn Modul 3 ruht; sonst springt er: Animation 26, 80 Takte unverwundbar, dann steht er auf dem Platz, dessen nächster Held am weitesten weg ist (`0x464b50`), um 180 Grad gedreht.
- Blitz zählt bei ihm 0,22, er zuckt nur auf Drehhiebe.

Nicht belegt oder anders: Nach der dritten Welle kämpft er mit der KI der Engine. Das Skript legt ihn auf y = 1420 an, der Boden liegt bei -62; er wird beim Start auf den Boden gestellt (Annahme: im Original fällt er).

Nicht gebaut: Animationstempo (75000/65536 zu Beginn, nach einem Sprung Lebensanteil mal 1,2 plus 0,2) und der Sprung, wenn er länger als 160 Takte im Trefferzustand hängt.

Folge für das Spielen: Die Wanderer des Raums belegen Gegnerplätze (höchstens acht). Solange die nächste Welle keinen Platz hat, springt er nur. Die Route `25_grabung` erschlägt deshalb drei Golems und wirft einen Feuerzauber auf die Männer.

## fsamnimp, Art 13 (Karte 3583)

gno/screen2 legt vier Golems und den Schamanen (Typ 135) an und gibt ihm mit 262 (Modul 3, Feld 1) ein Generatorprogramm: bis zu 16 weitere Golems, einer, sobald weniger als fünf Gegner im Raum sind. Umsetzung `engine/game/combat_shaman.cpp`, Test `combat_shaman`.

Belegt an der Exe und an den Daten:

- Nur der Golem kann liegen bleiben (`chars/golem/golem.sct`: Merker `0x1000000` in object_p + 32, Grenze 4 in character_stats_p + 164). Solange ein Schamane lebt, stirbt er nicht (`0x47e420`): Leben = Höchstwert durch 2 je Tod, er liegt unverwundbar. Der vierte Tod ist endgültig. Er steht auf, wenn der Schamane ihn belebt oder stirbt (`0x480450`, Animation 113).
- Der Schamane (`0x4668d0`) ist unsichtbar und greift nicht an. Kommt ein Held näher als 500, geht er auf 1200 Abstand. Alle 100 Takte sucht er den nächsten liegenden Golem, geht hin, zeigt sich, wartet 100 Takte, spielt Animation 96 und belebt ihn bei Takt 22; danach ist er wieder unsichtbar. Sichtbar kann man ihn schlagen.
- Gibt es keinen Golem mehr, zeigt er sich und kämpft.

Vermutet oder anders: Der Generator läuft nach seinem Tod weiter (er ist in der Exe eine eigene Aufgabe, ein Anhalten beim Tod wurde nicht gefunden). Unsichtbar ist hier wie bei 170 (nicht gezeichnet, nicht anwählbar). Der Ort beim Ausweichen ist eine eigene Wahl aus zwölf Richtungen; nach dem letzten Golem kämpft er mit der KI der Engine.

Nicht gebaut: die Effekte beim Erscheinen und Beleben, Animation 91 des Schamanen bei neuen Golems, und die Generatoren der Schamanen vom Typ 106 (gno/libarea2, 4, 5; sie haben keine KI-Art 13).

Folge für den Durchspiel-Lauf: gno/screen2 dauert mit den 16 Golems deutlich länger. `06_keller` wartet vor dem ersten Raum 300 Takte, damit es bei einer Heilung bleibt; das verschiebt nur den Würfel.

## Rattengott und Tarasque, Art 8 (Karte 3583)

`fratgod` (rain/ratunder) und `ftarasqu` (verdante/swamp3), Funktion `0x4697c0`, in der Exe `ai_tarra`. Umsetzung `engine/game/combat_tarra.cpp`, Tests `combat_ratgod` und `combat_tarasque`. Die Zahlen stehen in `chartemp.sct`: Anlauf 4 bzw. 100 Takte, Nahkampf 500, Pause 200, Schwäche Satz 16 bzw. 2.

Belegt an der Exe:

- Auftritt (Animation 128), dann Nahkampf mit der eigenen KI: immun gegen die Sätze 0xff, Sätze 0xff00 zählen 0,22.
- Danach abwechselnd: geladener Zauber (Animation 57; solange schwach gegen seinen Satz und immun gegen alle anderen; ein Treffer, der ihn zucken lässt, bricht ab), dann Pause; schwerer Hieb (Animation 58, Angriffscode 16 mit doppelter Stärke).
- Nur der Rattengott zaubert sofort, wenn er im Nahkampf mehr als 7 Prozent seines Lebens verliert.
- Beim Zaubern, in der Pause danach und beim Hieb zuckt er nicht (Merker 0x8000000).

Vermutet oder anders: Der Zauber ist der Flächenzauber seiner Kugel aus `chartemp.sct` in der Stufe von dort (`0x471ea0` mit dem Gegenstand in Platz 2). Das Zucken bricht über die Trefferphase der Engine ab.

Nicht gebaut: die Ladeeffekte und Töne, der Zusatz im Trefferbild des schweren Hiebs (`0x48aa30`) und der Gegenstand 83, den die Tarasque bei jedem zweiten abgebrochenen Zauber fallen lässt.

## ffirel, Art 10 (Karte 3583)

verdante/arena legt ihn mit 151 an (Typ 0), wartet mit 101 auf Zustand 1 und schickt dann mit 262 an Modul 2: fünf Feuerlöcher (Felder 0, 1), Startloch (2), zwölf Wurfplätze (13, 14) und den Gegnertyp der Feuergeister (11, Wert 1). Umsetzung `engine/game/combat_firel.cpp`, Test `combat_fire_boss`.

Belegt an der Exe (`0x45a460`) und an den Daten:

- Masken: Satz 2 trifft 1,81 mal, Feuer und Fäuste gar nicht, die Sätze 0x330000 zählen 0,22 (darunter die Schwerter der Gruppe).
- Er steht in einem Loch. Ist ein Held näher als 600, taucht er ab (Animation 58, unverwundbar und unsichtbar), 180 und noch einmal 180 Takte später kommt er wieder (Animation 57). Sonst schießt er alle 180 Takte zweimal (Takt 13 und 20 der Animation 59, Geschossart 10: Satz 0, Feuer, Tempo 25), ohne zu zucken.
- Unter 75, 50 und 25 Prozent Leben wirft er 1, 2 oder 3 Feuergeister: ein Feuerball auf einen Wurfplatz setzt beim Aufschlag einen ab (`0x45b0a0`, Merker `0x200000`). Sind alle da, taucht er ab, bis kein anderer Gegner mehr lebt.
- Mehr als 120 Takte im Trefferzustand: er schießt sofort.

Vermutet oder anders: Er wählt das Loch einmal zu Beginn (das nächste beim Helden, `0x45b2b0`). Die Exe wählt neu, wenn er den Helden aus den Augen verliert; das ist nicht gebaut. Steht der Held so, dass kein Wurfplatz passt, nimmt er den nächsten bei sich (die Exe sucht weiter).

Nicht gebaut: die Feuerlöcher als Effekte, Töne, und der Gegenstand 83, den jeder Geist mitbekommt.

Folge für den Durchspiel-Lauf: `15_sumpf` stellt David weiter als 600 vom Loch und wirft Eiszauber; vor der Truhe in verdante/swamp3 wartet der Lauf auf das Ende des Kampfs.

## fyimpboss, Art 3 (Karte 3815)

gno/libarea5 legt ihn mit `create_enemy(119, 0, ...)` bei (-603, -997, -4344) an (Skript 17, danach `start_boss_fight` 259, in der Engine ohne Wirkung) und lässt dann die Bezerker-Imps (Skript 22) und Davids Gefährten kämpfen. Umsetzung `engine/game/combat_impboss.cpp`, Zustandsnummern der Exe, eine Funktion je Zustand (`ImpBossStep`). Tests `combat_impboss_data`, `_near`, `_smash`, `_spit`, `_save`.

Belegt an der Exe (GOG 1.23, KI-Funktion `0x4570e0`, Sprungtabelle `0x457848`, Byte-Tabelle `0x457890`; die Funktion endet vor `0x457970`, das ist der Feuerdämon) und an den Daten:

- Zustand im KI-Block + 0x1ac, Zähler + 0x1b4 und + 0x1b8. Die Tabelle belegt 0 bis 12, 20, 21, 22 und 31; 13 bis 19 und 23 bis 30 tun nichts, 0xffff löscht nur zwei Merkwörter (`0x7f36c8`, `0x7f36cc`, vermutet Bildschirmzittern, siehe unten). Ohne Ziel (`+0x9e4`) geht jeder Zustand außer 0 und 1 in 12 und wartet.
- 0 (`0x457195`): Merker `0x800` und `0x8000000` an der Figur, weiter nach 1, dann 2. Nichts in der Funktion löscht sie: `0x800` überspringt die allgemeine Wahrnehmung der Figur (`0x482...`: dort wird bei gesetztem Bit der Wahrnehmungsteil ausgelassen), `0x8000000` ist der Merker "zuckt nicht". Treffer lassen ihn nie zucken und wecken nicht die KI der Engine.
- 2 (`0x4571eb`): Abstand in der Abstandstabelle der Figur (`[Figur+0x7c]+0x12c + 28 * Index des Ziels`, dieselbe Tabelle wie in `0x483aa0`) kleiner als 3 mal die Summe der Körperradien (`character_stats_p + 52`, bei ihm 120): Zähler 25, Zustand 9. Sonst, wenn der Pfad zum Ziel fehlt (`0x4b4650`, Pfadsuche `0x4b6ce0`): Zustand 20. Sonst `0x4b1f60(Figur, Ziel, 490.0)`: sucht auf einem Ring (490 mal 2,0, also 980 um das Ziel, ab der Seite des Bosses, in Schritten zu 30 Grad) einen Punkt mit Sichtstrahl und geht hin: Erfolg Zustand 3 mit Zähler 200, Misserfolg Zähler 25 und Zustand 9. Danach in jedem Fall: steht das Ziel um mehr als 20 höher (`[0x6ab0a0]`, 20,0), geht er zu ihm (`0x457920`), setzt `+0x1b8` auf 45 und wechselt nach 21.
- 3, 4: der Weg (Zustand 3 wechselt nach 20, wenn der Weg abreißt, nach 21 wie oben, nach 4, sobald er angekommen ist; 4 nach 5, sobald er steht). In beiden zählt `0x4578b0` den Zähler herunter und ruft nach 200 Takten 2.
- 5: zum Ziel gehen (`0x457920`: Zielpunkt in `[Figur+0x7c]`, Gehauftrag `0x47f570`), nach 6.
- 6: ist er angekommen (`0x4578f0`: Figurzustand 8 und `[Figur+0x7c]+0x28` gleich 0, setzt Figurzustand 13), `+0x1b8` gleich 35. Steht er (Figur + 0x14 gleich 13), zählt `+0x1b8` herunter; bei 0 beginnt der Hieb 28 auf das Ziel (`0x497520`), Stimme 1, Zustand 7.
- 7: steht er wieder, ohne dass das Wirkbild erreicht war: Zähler 25, Zustand 9. Sonst beim Bild 24 (Wort 6 des Angriffssatzes): Effekt `misc` 5 (Befehl 4, Satz 48 in `damage.sct`, Element Erde, Grundwert Fläche 10, Wörter 5 und 6: 160 und 650) an `[Figur+0x7c]+0x84`, Stimme 2, die beiden Merkwörter auf 1, Zustand 8.
- 8: steht er, spielt er Animation 122 (`pfew`), die Maske `character_stats_p + 116` (mal 1,81) bekommt 0x280100 (Klingen, Fäuste und 0x100), Zähler 150, Zustand 9.
- 9: Zähler herunter; bei 0 die Maske wieder ohne 0x280100, Hieb 29 (Ausfall, Platz 10 der Figur: `yimpstmp`) auf das Ziel, Zustand 10.
- 10: wie 7 (steht er früher: Zähler 25, Zustand 9), beim Bild 24 Effekt `misc` 5 am Knoten 34 (gelesen aus `[Modell + 0x88] + 0xac`: Knoten 34 mal 4, Lage im Knoten), Stimme 2, Zustand 11. 11: steht er, nach 2.
- 20: ist er zum Stehen gekommen, geht er zum Ziel (`0x457920`), `+0x1b8` gleich 45, Zustand 21. 21: nach der Ankunft Blickmodus auf das Ziel (`[Figur+0x70]+0x6c` gleich 2, `+0x68` das Ziel); steht er und ist `+0x1b8` herunter, beginnt die Spuck-Animation (Platz 91, `0x47efa0`), Zustand 22. 22: im Bild 28 (das Bild, das er in diesem Takt überschreitet, `[0x6ab0a4]`, 28,0) eine Spucke der Geschossart 0 (`0x475eb0`, Tabelle `0x6b9698`: Tempo 40, Satz 45 in `damage.sct`, Element Säure, Grundwert Geschoss 20) vom Knoten 6 auf das Ziel; steht er, nach 2.
- 31 (`0x457813`): geht zum Platz (-263, -998, -4437) (`0x6b8418`, `0x4b17d0`), und wenn er dort steht, nach 2. Gewählt wird er vor dem Sprung in die Tabelle, wenn eine Prüfung auf dem Boden unter ihm (`0x4b4920` auf `[[Figur+0x7c]+0x44]+0x28`) anschlägt.
- Daten (`chars/yimpboss/yimpboss.sct`, `chartemp.sct`): Typ 119 `grow_big_yellow_imp`, Figurnummer 1703936, 60 Lebenspunkte, Stufe 2, Radius 120, Höhe 300, immun gegen 0x10000 (Schleuder). Eigene Angriffe: Platz 0 und 1 `yimpsmsh`, Platz 10 `yimpstmp`, je Knoten 19 und Trefferfenster 15 bis 24. Die Angriffscodes 28 und 29 wählen Platz 0 bis 5 bzw. 10 und 11 (`0x48deb0`). Animationsplätze 91 `yimpspit`, 122 `pfew`, 38 `diedrop`. Die KI-Art steht in `chartemp.sct` als `3 2 -1`, dazu Modul 0 mit Wert 2 und Paar (3, 360). In der Funktion selbst steht kein Zufallsaufruf.
- Wahrnehmung (`0x468620`): für `0x4570e0` gilt derselbe Weg wie für die übrigen Gegner (ein Ziel, das nicht mehr in der Wahrnehmungsliste steht, `0x468e50`, wird verworfen, dann Wahl nach dem Modus in `KI+0x16c`); nur der Feuerdämon `0x457970` hat dort einen Zweig ohne die Prüfung.

Vermutet, vereinfacht oder eigene Regel:

- Das Ziel ist der nächste lebende Held der Heldenliste, bis er stirbt (die Exe wählt über das Verhaltensmodul 0 mit Wert 2; der Radius 360 aus dem Paar ist nicht geprüft).
- "Steht" (Figurzustand 13) ist hier: kein Gehauftrag, keine Animation, kein Kampfzug. "Angekommen" ist das Ende des Gehauftrags der Engine (`approach` bis 80 Prozent der Reichweite, wie die allgemeine KI), nicht der Zähler `[Figur+0x7c]+0x28`. Der Ring ersetzt den Sichtstrahl durch einen vorhandenen Weg. Dass beim Abreißen des Wegs (Zustand 3, Bedingung `[Pfad+0] == 0` und `[Pfad+4] == 4`) nach 20 gewechselt wird, ist nicht gebaut.
- Die Hiebe 28 und 29 laufen über die Nahkampfregeln der Engine (Trefferfenster, Waffe, Reichweite); die Erdwelle kommt als Fläche dazu: ein Rechteck vor ihm, Halbbreite 160, Länge 650 (Wörter 5 und 6 des Satzes, Deutung wie beim Schlag von dragade offen), nur auf die Heldenliste, ihre Streuung würfelt der Kampf. Sie liegt hier am Boss statt an `[Figur+0x7c]+0x84` bzw. Knoten 34 (die Engine hat keine Knotenlagen).
- Die Spucke fliegt gerade auf Davids Brust aus zwei Dritteln der Körperhöhe statt vom Knoten 6, Säure mit dem Bild der Säurekugel; der Flächenanteil des Satzes (50, Radius 300) fehlt wie bei der Kugel von dragade.
- Beim Hieb wirkt die Exe-Tabelle `0x48e680` vermutlich mit einem Zufall unter den Varianten (Platz 0 bis 5); hier gilt immer Platz 0.

Nicht gebaut: Zustand 31 (Auslöser nicht gelesen, ohne ihn bliebe der Code unerreichbar), die beiden Merkwörter `0x7f36c8` und `0x7f36cc` (gesetzt vom Wirkbild des Hiebs bis zum Stehen, vermutet Zittern des Bildes), die Stimmen 1 und 2 (`0x502b60`), der Blickmodus-Eintrag `[Figur+0x70]+0x6c` (die Engine dreht ihn zum Helden), `0x6b8418` und der Todesablauf (die Engine spielt `diedrop` wie bei anderen Gegnern).

Spielstand: Kampffassung 18 (Zustand, Zähler, Ziel, letztes Bild, Gehen), ältere Stände bleiben lesbar. Kein Raum der Durchspiel-Routen legt ihn an, der Durchspiel-Lauf bleibt im selben Takt.

## Weitere KI-Arten (Karte 3583)

Alle Endgegner-KIs der Tabelle `0x6b6e50`, die ein Raum der Spieldaten anlegt, sind nachgebaut (Art 3 fyimpboss, 8, 10, 11, 12, 13, 14, 16, 18, 19). Alles andere kämpft mit der eigenen KI der Engine.

Angriffslust (`ai_level`): `chartemp.sct` führt je Gegnertyp die KI-Art, bei einer Art einen Wert und Paare bis -1, dann Verhaltensmodule [Nummer, Wert, Paare, -1] bis -1 (Exe `0x451900`). Die Stufe ist der Wert von Modul 7. Vorher las die Engine das erste Paar mit Schlüssel 7 und bekam bei Art 14 die Sprungwahrscheinlichkeit (40, 50, 100) und bei `fplguebos` 75. Test `gamedata_enemies`.

## Ende eines Bosskampfs (308)

308 (`end_boss_fight`, zwölf Raumskripte) blendet nur den Menütext `LEVELUP` ein: x = 328 minus halbe Breite, y = 230, 350 Takte lang, die Farbe wechselt alle 16 Takte (Exe `0x50cd00`, Zeichnen `0x50cd80`, Zähler `0x50d090`). Die Stufe setzt das Skript selbst mit 266. Die deutsche `global.eng` hat keinen Schlüssel `LEVELUP`; die Textsuche (`0x49ebd0`) liefert dann den Platzhalter `common_missing` (aus dem Code abgeleitet, nicht am laufenden Original gesehen). Die Engine zeigt dort `LEVELUP`. Die beiden Farben sind vermutet. Test `combat_level_up_banner`.

## Gegner nach einem Endgegner (133)

Vier Raumskripte rufen 133 nach dem Tod eines Endgegners (arena, blacjohn, icecave4, screen6). Umsetzung `CombatSystem::sweep_tick`.

Belegt an der Exe (133 = `0x4c97e0`, wiederkehrende Aufgabe `0x4c9c10`):

- Sie geht die Gegnerliste durch. Je 10 Takte stirbt ein lebender Gegner im Zustand 13 (Figur + 0x14, dasselbe Wort wie `object_p + 20`): Lebenspunkte 0 und die Todesroutine der Figur.
- Den Anfangszustand setzt `0x451900` aus Wort 1 des Eintrags in `chartemp.sct`. Fliegende beginnen in 16 und bleiben leben. 600 Takte nach dem letzten lebenden Gegner endet die Aufgabe.

Vereinfacht: statt des laufenden Zustands zählt hier der Anfangszustand der Vorlage; Figuren ohne Vorlage (mit 147 angelegt) gelten als stehend. Eigene Regel: ein Raumwechsel beendet die Aufgabe.

Offen: lebt beim Tod des Feuerdämons noch ein `fwingimp` (Zustand 16), wartet gno/screen6 auf null Gegner, während der Spieler keine Eingabe hat. Nach der Exe wäre das auch dort so, am Original nicht geprüft. Test `combat_boss_sweep`.

## fangus (Karte 3509)

winter/icecave4 legt `fangus` mit 147 an, schickt ihn zum Tor, gibt ihm mit 83 das Verhalten 6 und wartet, bis 101 mit Feld 2 den KI-Zustand 2 meldet.

Belegt an der Exe (KI-Funktion `0x454960`, Tabelle `0x6b6e50` + 6 * 0xb0): Zustand 1, bis er steht und sein Weg zu Ende ist; Zustand 2 mit Animation 57; danach Zustand 3 (Tür bewachen). Bis Zustand 3 ist er gesperrt (Merker 0x8800000).

Nicht gebaut: das Bewachen der Tür (Zustände 3 und 4, `0x455590`, Wurf `0x499600`, Rundschlag `0x471ea0`) und der eigene Tod (Zustände 6 bis 8, Rückruf `0x4555e0`). Er kämpft nach dem Auftritt mit der eigenen KI und stirbt wie andere Gegner. Test `combat_fangus`.

## Laufgruppen (Karte 3467)

Raumskripte schicken mehrere Figuren gemeinsam los: gno/boilarea (zwei Imps in der Tür-Szene), rain/river (die Gruppe), haven/h_campbt und haven/h_cavext. Umsetzung in `engine/game/group_api.cpp`.

Belegt an der Exe (GOG 1.23, Funktionstabelle `0x6bd3c8`):

| Nr | Adresse | Wirkung |
|---|---|---|
| 98 | `0x4b1f30` | neue leere Liste (Zähler 0), Rückgabe ihr Zeiger |
| 4 | `0x4ad680` | Figur vorn in die Liste (`0x4d4ee0`), auch doppelt |
| 99 | `0x4b2170` | die erste Figur der Liste (zuletzt hinzugefügt) geht zum Ziel (auf den Boden gesetzt), jede weitere zum ersten freien Platz auf einem Ring mit Radius 2 * (r erste + r eigene) darum; frei heißt gerade Strecke auf dem Boden (`0x4b5bf0`); ohne freien Platz bekommt sie keinen Auftrag |
| 46 | `0x49ccf0` | wie 43: Punkt B des Türsatzes, dann 99 dorthin |
| 45 | `0x4af0e0` | 1, wenn keine Figur der Liste mehr läuft (leere Liste: 1) |
| 69 | `0x4b0d60` | Liste freigeben |

Vereinfacht oder vermutet: ein Radius für alle Figuren (50, die Exe liest ihn je Figur); die Startrichtung des Rings (+z) und gleiche Winkelschritte (die Exe addiert den Winkel bei jedem Versuch auf); ohne freien Platz geht die Figur hier zum Ziel selbst; die Exe lässt die Figuren je nach Abstand versetzt loslaufen (bis Anzahl * 8,75 Takte, `0x4add50`, `0x4b4480`), hier laufen alle sofort. Für 45 liest die Exe je Figur ein Merkwort (`+0xd8+0x1c`), das der Laufauftrag auf 1 setzt; dass es am Ziel wieder 0 wird, ist vermutet, hier zählt, ob die Figur noch einen Weg hat. Die Liste liegt in den Objektfeldern der Spielvariablen und damit im Spielstand.

Test `game_group_walk`: die Tür-Szene in gno/boilarea läuft durch (Eingabe 2, zwei Imps kommen und gehen, Eingabe wieder 1). Andere Tests, die gno/boilarea nur als Prüfraum benutzen, starten sie in `room_state` 2 (ohne die Szene des ersten Besuchs).

Offen: Gefährten folgen auch während eines Gruppenwegs dem primären Helden, ihr Platz auf dem Ring kann davon überschrieben werden; haven/h_campbt, haven/h_cavext und rain/river mit Gefährten sind nicht durchgespielt. Die übrigen Räume mit 138 sind nicht gezielt über ihre Schwellen gespielt (eine Stichprobe ohne festen Test fand keine hängende Szene).

## Gegnergeneratoren (Karte 3293)

`run_enemy_generator` (164) und `run_wandering_generator` (165) bekommen ein Datenfeld (Wörter bis -1) und eine Verzögerung in Takten, liefern ein Handle; `is_generator_finished` (9), `is_wandering_generator_finished` (10), `is_generator_active` (290), `is_wandering_generator_active` (291) fragen es ab. Umgesetzt in `engine/game/generators.*`, Aufbau und Ablauf an der Original-Exe belegt (GOG 1.23: Einleser `0x4c7760` und `0x4c7b70`, Zustandsautomaten `0x4c8060` und `0x4c85d0`, Abfragen `0x4c67d0` bis `0x4c9440`; keine eigene Opcodetabelle, ein Switch je Befehl).

Feindgenerator, Befehle: 0 Entstehungsort (0 Türen als Buchstabenindex, 1 bis zu 32 Lagen, 2 Ring um einen Helden), 1 Wellenzahl und Typliste (Nummern wie `create_enemy`), 2 Gegner je Welle, 3 Startplatz in der Liste, 4 Ziel (Held oder Ziellagen), 5 Pause (fest oder zufällig), 7 Auslöser der Welle (sofort, weniger als N Gegner im Raum, Datenwort), 8 Reihenfolge der Orte, 9 Zielwahl. Eine Welle erscheint nacheinander mit der Pause, nie mehr als acht Gegner im Raum, an festen Lagen nur, wenn keine Figur näher als 100 steht. `finished` gilt erst, wenn alle Wellen erzeugt und alle Gegner tot sind, `active` nur solange Wellen ausstehen.

Wanderer (vereinfacht): Befehle 0, 8, 12 (Typliste), 14 (Anzahl), 17 (Bedingungen), 18 (Wahrscheinlichkeit). Die Gruppe steht an den Lagen (eingefroren), bis eine Bedingung eintritt (Abstand, Kugel, Quader, sofort; ohne Bedingung sofort), greift dann an; fertig, wenn alle tot sind.

Nicht umgesetzt oder offen: Beute (Befehl 10), Unterdrücken der KI (11), Gruppennummer (6), Meiden der Eingangstür, Befehlslisten der Wanderer (15, 16; Befehl 16 im Modus 1 hinge im Original vermutlich), Befehle 13 und 19. Spielstand Version 8 speichert die Generatoren; ein Raumwechsel verwirft sie. Tests `generators_enemy_waves` (rain/adesew02), `generators_wandering` (haven/pathend), `generators_savegame_roundtrip`.

## Der Autopilot im Kampf (Karte #3823)

Der Autopilot (`Autopilot::dodge_swing` in `engine/game/autopilot.cpp`, Routenfahrer und Kampf-Bot des Durchspiel-Laufs, `docs/durchspielen.md`) kämpft nicht mehr nur mit dem Schlag auf den nächsten Gegner, sondern wie ein Spieler, der den Schwung sieht. Er benutzt nur Spielerbefehle (Schlag, Ausweichen).

- Holt ein Gegner im Umkreis von 350 Einheiten aus (`Phase::Attack`, Treffer noch nicht gewertet), schlägt der Held nicht zu: ein Hieb legt ihn für seine ganze Animation fest (`attack_at` nimmt in der Zeit keinen Befehl an), der Treffer träfe ihn. Vier Takte vor dem Treffer des Gegners (`phase_start + hit_frame`) gibt er den Befehl "Ausweichen". Gemessen am Lauf (je Startwert bis `06_keller`, Keller von Gno): Vorlauf 2 Takte 14 von 16 grün, 3 Takte 14 von 16, 4 Takte 32 von 32 (Startwerte 1 bis 32), 5 Takte 15 von 16, 7 Takte 4 von 8; ohne die Taktik 6 von 8 (Startwerte 1 bis 8).
- Das Ausweichen schützt nur vor Hieben. Dass es den ganzen Schaden der Animation verhindert, ist eine eigene Regel der Engine (`apply_hit`, Handbuch S. 7 sagt nur "Ausweichen"). Zauber und Feuerbälle (Dämon in gno/screen6) gehen durch `take_damage` und kennen kein Ausweichen, der Schild fängt sie nicht.
- Damit der Held nicht ewig nur ausweicht (zwei Imps holen abwechselnd aus, Fledermäuse im Takt der Ausweichanimation), schlägt er nach 80 Takten Abwehr am Stück 90 Takte lang zu.
- Nur wer die Ausweichanimation hat (`CombatSystem::can_dodge`), weicht aus. Ohne sie tut der Befehl nichts (`start_dodge`).
- Verworfen am Lauf: mit dem Schlag auf den Moment warten, in dem der Gegner nach seinem Schwung in der Erholung steht (`cooldown_until`, nur Gegner in Ruhe 8 von 16 grün bis `06_keller`, mit Gegnern am Ende ihres Schwungs 4 von 8). Das hielt David bei Golems und Imps so lange zurück, dass er mehr Treffer nahm.
- Der Routenfahrer schickt den Held beim Angriff auf einen Blocker nicht alle 8 Takte neu los, solange er läuft. Belegt: in chains/arches (Startwert 2) stand David 6000 Takte auf demselben Punkt, mit einem Weg aus drei Punkten auf Index 1, bis die Wiederholung wegfiel. Vermutet, nicht gezeigt: jeder Angriffsklick setzt den Weg neu (`walk_to` setzt die Lage auf den ersten Pfadpunkt zurück), und ein Held abseits des Netzes kam so nie an.

Erfahrung und Stufen (geprüft für Karte #3823, ob sich David durch Üben überleveln lässt): Silver hat keine Erfahrungspunkte der Helden. Belegt: im Handbuch (S. 1 bis 17) steht keine, die Skriptfunktion für Stufen ist `set_char_lvl` (266) mit 31 Aufrufen an festen Stellen der Handlung (nach Endgegnern, zusammen mit `end_boss_fight` 308, "LEVELUP"), die Zeichenketten der Exe nennen nur `magic_orb_experience_p` und "Exception in update char magic experience" (Kugeln, nicht Helden), und `rules::xp_for_kill` hat keinen Aufrufer, `rules::xp_for_level` nur die Textübersicht (`-gamedata rules`) und seinen Test (`docs/module-spieldaten.md` nennt beide eigene Regel, der Kampf vergibt keine Erfahrung). Die Engine baut deshalb kein Erfahrungssystem nach, das es im Original nicht gibt. Vermutet, nicht an der Exe nachgeprüft: dass es kein verstecktes Feld für Heldenerfahrung gibt. Kugeln steigen durch Gebrauch (eigene Zahlen 20 und 60 Einsätze), vor Winter hat David keine.

### Feuerdämon im Durchspiel-Lauf (Karte #3842)

Startwert 9 starb in 06_keller am Feuerdämon, Startwert 10 nach der Änderung für 9 auch. Gemessen am Protokoll (`.local/playthrough/playthrough.log`):

- Belegt am Lauf: David trifft den Dämon in gno/screen6 bei etwa jedem dritten Hieb (3 Treffer, 5 Fehlwürfe der Trefferwahl, 7 Hiebe ohne Ergebnis in rund 800 Takten, die Hiebe ohne Ergebnis sind vermutlich unterbrochen: ein Treffer der Imps oder Feuerbälle bricht den Hieb ab, nicht nachgeprüft). Jeder Treffer kostet eine Salve: zwei gerade Feuerbälle zu je 4 Lebenspunkten (Schadenssatz 0), dazu verfolgende Bälle zu 8 bis 10 (Satz 46) und die Imps (1 bis 2 je Biss). David hat bis zur Stufe nach dem Dämon höchstens 96 Lebenspunkte und kommt mit 40 bis 96 an.
- Belegt am Code: ein Feuerball geht durch `take_damage` (kein Ausweichen, kein Schild, keine Rüstung); die Regel, wen ein gerader Ball trifft ("wer beim Einschlag am Zielpunkt steht", `MagicSystem::hit`), ist eine eigene Regel der Engine. Ob die Exe den Schild gegen Zauber gelten lässt, ist nicht geprüft.
- Der Autopilot (`Autopilot::sidestep`, `Playthrough::harasser`) hält sich an diese Regel, die Engine bleibt unverändert: sieht der Held einen geraden Ball auf seine Stelle fliegen, tritt er 220 Einheiten seitlich aus dem Weg (nur wo das Wegenetz es erlaubt) und schlägt nicht zu, bis der Ball eingeschlagen ist; ein Held mitten im Hieb versucht es im nächsten Takt wieder. Verfolgende Bälle trifft er damit nicht. Beim Angriff auf ein Ziel (`attack`) schlägt er zuerst Gegner mit höchstens 5 Lebenspunkten in 200 Einheiten Nähe (Imps), weil jeder ihrer Bisse den Hieb aufs Ziel abbricht (vermutet).
- Gemessen (je Startwert bis `06_keller`): vorher Startwerte 1 bis 20 mit 18 von 20 grün (9 und 10 rot, mit dem Vorsatz "nur der Schwung des Ziels zählt" beim Ausweichen), mit dem Seitenschritt 19 von 20, mit dem Schlag auf die Imps zuerst 20 von 20 und 30 von 30 für 21 bis 50. Verworfen: Ausfall statt Hieb auf den Dämon (Reichweite mal 1,35 ist eine eigene Regel, 17 von 20, schlechter).
- Nicht versucht: Essen im Rebellenlager oder in verdante/exbarrac kaufen (David hat dort 0 Gold, das Gold aus gno/gnostair kommt erst später, der Rückweg zu Fuß ist lang), Rüstung (im Rucksack keine), Zauber (David hat vor Winter keine Kugel).
