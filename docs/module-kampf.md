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
| `engine/game/combat_ai.cpp` | Gegner-KI und Gefährten: Ziel wählen, nähern, angreifen, zurückweichen |
| `engine/game/combat_parry.cpp` | gewürfelte Abwehr: Schild, Waffenparade, Ausweichen ("Parry roll") |
| `engine/game/combat_round.cpp` | attack round: the attackers of one target strike one after another ("Parry roll") |
| `engine/game/combat_circle.cpp` | foes without a place in the attack round circle their target ("Parry roll") |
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
   Höhe und Abstand (belegt, Exe GOG 1.23): ob eine Figur nah genug zum Zuschlagen ist, entscheidet der Abstand im Raum, also mit Höhe (`0x48c700` füllt die Abstandstabelle mit `0x4db180`), abzüglich beider Körperradien gegen die Reichweite des Angriffs (`0x483aa0`, `0x487fa0`). Am Hang geht die Figur deshalb von selbst näher heran (winter/icecave4). Passt die Höhe nicht, geht auch der Angriffsklick erst zum Ziel, statt stehend in die Luft zu schlagen (chains/arches: Fledermaus 280 unter der Treppe, Karte #4086, Test `combat_reach`). Der Treffer (`0x484490`, `0x493720`) verlangt, dass die Hüfte des Angreifers oder ein Punkt des Waffenschwungs in der Höhe des Ziels liegt (Hüfte des Ziels plus minus halbe Körperhöhe, `character_stats_p` + 48) und prüft dann in der Ebene ein Dreieck aus Angreifer und Schwung gegen den Körperradius (+52). Vermutet oder vereinfacht: statt Hüfte und Schwung gilt hier, dass sich die Körperhöhen von Angreifer und Ziel überschneiden; in der Ebene bleiben Reichweite, Winkel und der Radius aus dem Modell (eigene Regeln).
5. Jeder Hieb in Reichweite und Winkel trifft, ohne Würfel und ohne Rüstung, mit dem Schaden der Exe (`rules::melee_damage`, Abschnitt "Schaden eines Hiebs"). Geschosse und Zauber siehe "Schaden von Geschossen und Zaubern".
6. Abwehr: während der befohlenen Ausweichanimation kein Schaden (Handbuch S. 7, eigene Regel; gewürfelte Abwehr: "Parry roll" unten); Schild oben und Angreifer vor dem Verteidiger (±80 Grad, `0x4BB3A0`): der Schild fängt den ganzen Hieb, auch den, an dem er bricht. Nur Schilde von Helden und Freunden verlieren Stärkepunkte (`shield_left`, Holzschild 40) und zerbrechen bei 0 (Handbuch S. 11).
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

Charged shots of the magic weapons (kinds 7 to 9): `docs/module-gegenstaende.md`, "Charged shots".

### Schaden von Geschossen und Zaubern

`rules::shot_damage` und `rules::area_damage`, Test `gamedata_damage_formula`.

Belegt an der Exe (`0x495c10`, `0x4958f0`):

- Satz in `damage.sct`: Wort 0 Stufe, Wort 1 Grundschaden Geschoss, Wort 2 Grundschaden Fläche, Wort 3 wählt WISDOM (0) oder STRENGTH, Wort 4 Höchstwert (0 keiner).
- Pfeile und Wurfwaffen: es zählt RANGED, der Grundschaden wächst je Stufe um ein Fünftel plus die Stufennummer. Liegt die Stufe über der Grenze der Waffe (Wort 21 des Gegenstands), zählt die Grenze als Stufe und RANGED der Stufe 1, je Stufe um ein Fünftel gewachsen.
- Zauber (Merker 31 der Geschossart): der Grundschaden wächst je Stufe um 15 %.
- Treffer = Wert / Teiler der Stufe (`0x6baad8`: 40, 52, 68, 88 bis 2047) x Grundschaden. Gegner unter der Stufe aus Wort 0 treffen anteilig schwächer, mindestens 1. Davon 80 % fest plus 1 bis 40 % gewürfelt, danach der Höchstwert.
- Fläche: Wort 2 wächst je Stufe um ein Fünftel, die Abschwächung unter der Stufe aus Wort 0 gilt für jeden.
- Rüstung zählt bei beidem nicht (`0x4bb3a0`).

Offen oder vereinfacht: das befohlene Ausweichen halbiert in der Exe, hier wehrt es ganz ab (das gewürfelte halbiert, "Parry roll"); Mondmine und Zahn haben keinen direkten Grundschaden und ihre Explosion fehlt, sie treffen weiter nach `rules::ranged_damage` mit Rüstung.

### Schaden eines Hiebs

`rules::melee_damage`, Tests `gamedata_melee_damage` und `combat_reach`.

Belegt, statisch an der GOG-Exe 1.23 (17.12.2026), Funktion `0x4967E0`, Aufruf aus `0x4BB3A0`:

- Im Schadensweg gibt es keinen Trefferwürfel und keine Rüstung (`0x4BB3A0`, `0x48B590`, `0x496EB0`): jeder geometrische Treffer zählt.
- Bewaffnet (Waffenart 1 oder 7): `d = STRENGTH / Teiler der Stufe x Waffenwert x 1,2^(Stufe-1) x 0,5`, Teiler wie bei Geschossen (`0x6BAAD8`). Liegt die Stufe über der Grenze der Waffe (Wort 21), zählen die Grenze und die Grundstärke (`character_stats_p` + 0xAC) x 1,3 je Stufe, außer die Waffe (Wort 4) trifft eine Schwäche des Ziels (+ 0x74). Waffenwert je Angriffscode: 10, 11, 29 Platz 3; 12 bis 15, 30, 31 Platz 1; 16, 17 Platz 2; 18, 19, 28 Platz 0; 20 bis 27 feste Werte 10 bis 100 mit Mindeststufe (nur Gegner werden darunter anteilig schwächer).
- Passt die Waffenklasse (`0x48DFA0`) zu + 0xD8 und die Waffe zu + 0xDC, gilt `d x 1,7`.
- Ohne Waffe: `d = STRENGTH / Teiler x Grundwert x 1,2^(Stufe-1)`, Grundwert = Grundstärke x 0,04; mit + 0xD8 = 0x10000 und + 0xDC = -1 (Vorgabe aus `0x488800`, so bei den Golems) statt 0,04 je Angriffscode 0,5 (10, 11, 29), 0,25 (12 bis 17, 30, 31) oder 0,3 (18 bis 28).
- Danach Streuung `s = max(1, d x 0,4)`, Schaden = `1 + rand % s + 0,8 x d` (der feste Anteil nimmt den vollen `d`, `0x496DA2`), gerundet. Kritisch: Gegner 3 % x 1,72, Helden (Merker 4) und Neutrale (0x20000) 5 % x 1,85. Dass Merker 4 die Helden sind, zeigt die Unverwundbarkeit in `0x48B590`: Ziele mit Merker 4 nehmen 0 Schaden, alle anderen 10000.

Vermutet: die Deutung von + 0xD8 und + 0xDC als Lieblings-Waffenklasse und -waffe. Eigene Regel: Stufe auf 1 bis 16 begrenzt, ein eigener Würfel statt des `rand` der Exe.

Parry roll (verified statically, GOG 1.23; built in `engine/game/combat_parry.cpp`, tests `combat_parry_*`): while the attack animation runs, `0x47FC70` calls `0x483520` before the hit test, which walks the possible victims (`Combat::check_parry_round`, `0x482F00`). Each one except the controlled hero gets one d100 per swing (`Combat::hit_chance_roll`, `0x4966E0`). With A = words + 8 and + 0xC of the attacker's `character_stats_p`, D = + 0xC and + 0x2C of the target, the chance is `50 x A / D` below D and `100 - 50 x D / A` from there on (constant 50.0 at `0x6ADD30`), so 50 for equal values, minus word + 0x54 of the target's shield. A roll at or above the chance makes the target react. The dice never change the damage of a blow that lands.

- Not asked, and the roll is kept: a target that already dodges (0x1A), parries (0x25, or + 0x5FC pending) or holds its shield up (0x18). Asked in vain: a target that strikes itself, `0x48CD80` (lies, frozen, jumps, drinks), farther than its radius plus half the weapon reach plus the attack reach plus 10. A flinching target may react.
- `Combat::resolve_parry` (`0x4883C0`): no reaction when both look the same way within 45 degrees (struck from behind). Otherwise the target turns to the attacker. With a shield it raises it for 60 ticks, 2 are left after the blow (`0x4BB3A0`). With a melee weapon and a free side it parries (state 0x25, slots 17 and 18, starts 10 ticks before word 3 of the attack record) and every blow misses it (`0x484490`). Else it dodges (state 0x1A, slot 13 back, 14 or 15 to a side) and takes half the damage, at least 1 (`0x4BBF66`).
- Parry and dodge carry the figure along the root node of the animation: `dodgeb` goes 236 units back, 194 of them in the first 9 frames.

- Shield (`0x4BB3A0`, test `combat_shield_rules`): state 0x18 and an attacker within 80 degrees to each side. The damage becomes 0 in every case, also for the blow that breaks the shield. Strength (+ 0x15C) is only lost when the target has type flag 4 (heroes and friends) and not 0x4000000 (training fight), so the shields of foes and neutrals never wear.
- Special attack (test `combat_special_untouched`): the hit test for blows (`0x484490`) skips a figure in state 0x22, the special attacks in slots 20 to 26. Arrows and spells go through `0x4BB3A0` and still hurt, `0x48CD80` only spares it the flinch. The round attack in slot 27 (`0x471EA0`) has state 0x1F and can be hit.
- Attack queue (`0x483AA0`, test `combat_parry_guard`): the first in line waits while its target is in a swing (state 3). It rolls `0x4966E0` once for its own blow (flag 0x2000 at + 0x18 of the waiting figure). If that blow would be parried, the waiting figure gets flag 0x4000, and `0x482F00` lets it react to the next blow whatever the dice say. Both flags go when it strikes or reacts (`0x4883C0`). The swing it waits for is not touched: `0x47DE80` sets state 3 and rolls in the same call, so the flag only helps against another attacker.
- Attack round (test `combat_attack_round`): every target has one line of attackers (16 lines at `0x7F0540`). `0x4724F0` puts a figure at the end, after taking it out of its old line. `0x483AA0` lets only the first in line strike, the others in reach stand and wait. When the swing is over, `0x47FC70` calls `0x4724F0` again, so the striker goes to the end. A swing broken off by a hit keeps its place. A figure leaves the line when it dies (`0x47E490`), when its target dies or vanishes (`0x472720`), when it shoots (`0x482100`) and through script function 214 (`0x472930`). The controlled hero waits for nobody and leaves the line with his blow.
- Circling (`0x45E400`, tests `combat_circle_*`): behaviour module 7 (`0x45D5E0`) sends the levels 1 (heroic) and 2 (grunt) there; bezerk, devious and cowardly foes have functions of their own, types without the module (bear) none. Key 7 of the module in `chartemp.sct` (word + 0x540, 1 if missing) says how many attackers of its target a foe accepts, itself included (`0x45FBC0`): 1 for guards, captains and most others, 2 for grunts and lieutenants, 3 to 6 for rat raptors, catapult imps and little lizards. With bit 31 the limit is a random number from 1 to the high half (imps 4), drawn again after 300 to 500 ticks.
  - A foe comes up to the outer edge of the ring and joins the line if there is room (state 0x15). Otherwise it waits on the ring: 12 to 16 body radii (+ 0x34) of the target if that holds a melee weapon (`0x50ED80`), else 7 to 10. It looks for another point (0x14, `0x4B2730`: its own side first, then 30 degrees further to both sides) when it is nearer than the inner edge or farther than 20 (13) radii. A point on its own side it takes in steps with its eyes on the target (`0x45FA50`, states 0x18 and 0x19: slots 25 and 29 back, 26 and 30 forward), the rest it walks (0x16).
  - Within 6 radii of its own it takes the place of an attacker who stands farther away (`0x45FD30`). A blow that makes it flinch calls it into the line, if need be in place of the first one (`0x45FCF0`). While it waits outside the view of the target (`0x451190`, cosine 0.352) it pushes in the same way every 60 ticks with a chance of 11 in 101.
- Marks of the figure: 0x800 at `object_p` + 24 (exe + 0x18) means it never reacts (`0x482F00`), 0x4000 at `object_p` + 28 (exe + 0x1C) that it never dodges (`0x4883C0`), shield and weapon parry stay. Its own script sets them for many animals and bosses (`take_marks`). Script 3 of rain/temple sets 0x800 on nmuscles, which is why the one scripted blow fells him. Tests `combat_parry_marks`, `combat_parry_temple`.

Own rules: figures led by a boss AI of their own do not react and do not wait. The dodge the player commands stays on the spot without any damage. In the attack round a figure joins the line when it comes into reach, and one that is out of reach or held up keeps its place but lets the others strike; in the original it can hold up the line until the AI throws it out (`0x45FD30`). Circling leaves out figures whose target a script has set (`char_attack`); attackers that cannot act do not count for the limit; a foe that finds no point on the ring waits where it stands and still takes a free place, in the original it stands still; a way up to 5 percent longer than the straight line counts as free. Not built: the taunts in state 0xC (key 8, animations 0x81 and 0x82) and the special attacks in state 0x1D (keys 5 and 16 to 18).

Seite des Ziels (`0x4BB3A0`): Helden und Neutrale (Merker `0x20004`) sterben nicht am tödlichen Treffer, sie behalten 1 Lebenspunkt. Sind Gegner im Raum (Liste `ENEMY_L`), werden sie bewusstlos (`0x47F600`: `unc_fall`, dann `unc_pant`) und stehen auf, sobald kein Gegner mehr da ist oder sie geheilt wurden (`0x481ED0`, `unc_up`). Die Gruppe ist besiegt, wenn kein Held mehr steht (`0x48A030`), für David allein also sofort. Skriptfunktion 55 mit Zustand 6 meldet Bewusstlose wie Tote. Test `combat_knocked_out`.

Vermutet: Bewusstlose trifft nichts. `0x48CD80` ließe ihren Tod zu, ob die Exe sie überhaupt als Ziel nimmt, ist nicht gelesen. Game Over (`0x47F6A6`): nach jeder Bewusstlosigkeit, außer der Großvater (Figur `0x60000` mit Merker `0x20000`, `0x48A030`) steht noch; dann liegt David und der Großvater kämpft weiter. Offen: mit mehreren Helden in der Gruppe liest sich die Exe genauso (ein Bewusstloser beendet das Spiel, außer der Merker `0x6D378C` ist gesetzt); die Engine wechselt dort weiter zum nächsten stehenden Helden. Zucken beim nicht tödlichen Nahkampftreffer (`0x4BC59F`, Zustand 5, gleich für Helden und Gegner): nur wenn der Angriffscode des Angreifers (`[+0x70]+0x2C`) weder 28 (schneller Hieb) noch höchstens 5 ist; Figuren mit Merker `0x10000` zucken nur unter Code 20. Vermutet: eine laufende Reaktion beginnt beim nächsten Treffer neu (`0x4E6D70` nicht darauf geprüft). Die Sperre von 11 Takten bei `0x496EE9` gilt der schwebenden Schadenszahl (`0x497160`). Nicht gebaut: Zustand 0x1A halbiert den Schaden (`0x4BBF66`), Merker `0x4000000` und `0x400000` am Ziel (`0x4BBF8F`, `0x4BBFA1`).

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
- In Reichweite: zum Ziel drehen; Angriff (50 % schneller Hieb, 15 % Ausfall, je 15 bis 20 % Schwung rechts und links) und danach eine Pause.
- Rückzug: Feinde mit wenig Lebenspunkten laufen 500 Einheiten weg und kehren nach 2 s zurück.
- Fernkampf mit ausgerüsteter Fernwaffe ab 350 Abstand (BowShoot, Abschuss bei 60 % der Animation; Flug und Schaden siehe "Geschosse").

Angriffslust aus `chartemp.sct` Schlüssel 7 (`EnemyType::ai_level`, Zusammenhang mit den Langnamen belegt, Bedeutung vermutet), Zahlen eigene Regel:

| Stufe | Langname | Pause | Rückzug unter |
|---|---|---|---|
| 0 | bezerk | 4 Takte | nie |
| 1 | heroic | 8 | nie |
| 2 | grunt | 12 | 20 % HP |
| 3 | devious | 14 | 30 % HP |
| 4 | cowardly | 20 | 50 % HP |

Weitere eigene Regeln: ein angehaltener Feind wacht auf, wenn er getroffen wird (außer im Übungskampf und mit festem Ziel); eine kämpfende KI-Figur weicht bis auf 70 % der Summe beider Körperradien von ihrem Ziel zurück (sonst gibt es keine Kollision zwischen Figuren); Tiere und Ungeheuer mit eigenen Angriffen bekommen keine allgemeinen Menschenanimationen für Treffer, Tod, Ausweichen und Schild (am Bild verbiegen sie das Skelett), ohne eigene Todesanimation verschwinden sie nach der Liegezeit.

Belegt im Test: ein Grunt in 700 Einheiten bemerkt David, nähert sich und schlägt nach 36 Takten zu (`combat_enemy_ai`); Jug greift einen Grunt von selbst an, der Grunt fällt ohne Zutun des Spielers (`combat_companion`). Figuren weichen einander nicht aus (offen: Abstand zwischen Figuren).

## Tod

- Gegner: Todesanimation (Platz 38, Großvater `diedrop`, sonst 85 oder 23) bleibt auf dem letzten Bild (`Actor::hold`), die Figur zählt sofort nicht mehr (`get_num_of_enemies`, `is_char_handle_in_level`, `get_char_handle`) und verschwindet 2 s nach der Animation (eigene Wahl; ob das Original Leichen liegen lässt, ist offen).
- Räume: belegt ist nur, dass die Skripte selbst zählen und Ausgänge öffnen. davhouse act2 setzt nach dem Tod beider Grunts `room_state` 3 und `door_restriction_p` von {0, 1} auf {1}: Ausgang 0 (nach `verdante/barabott`) öffnet sich, Ausgang 1 (gorgback) bleibt gesperrt. Andere Räume prüfen `get_num_of_enemies() == 0` (aftsquar, atro4) oder setzen `is_room_cleared` selbst (atro1, arches: 171 Dateien lesen es). Die Engine setzt `is_room_cleared` nicht selbst.
- Held: Todesanimation, `CombatSystem::on_hero_died` (auch wenn ein Held bewusstlos zu Boden geht, für das Mod-Ereignis `on_hero_died`); war er primär, wird der nächste lebende Held primär (eigene Wahl). Alle Helden tot: `on_party_dead` und `party_dead()`. Die Rückrufe schreiben ins Log (`app/game_combat.cpp`); der Spielablauf (`app/game_shell`) fragt `GameView::party_dead()` und geht über `ShellFlow::party_defeated` nach Game Over (Laden, Hauptmenü, Beenden), 40 Takte nach dem Tod des letzten Helden, damit die Todesanimation zu sehen ist (eigene Wahl). `-game` läuft weiter.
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

`silver.exe -game -controls modern`, im Spielablauf `controls=modern` in silver.ini. W/A/S/D bewegt relativ zur Raumkamera (Kameraachsen aus PAK-Abschnitt 5 in die Bodenebene gelegt, `camera_ground_axes`; Bildschirm rechts ist gegen die Kameraachse `right`, weil `CameraProjection::project` spiegelt, `Command::MoveDir`, Gleiten über `NavMesh::slide`), Umschalt rennt; Hineinlaufen in eine Ausgangsschwelle (90 Einheiten) geht hinaus. Aktionstasten mit automatischem Ziel (nächster Feind im Kegel ±70 Grad bis 700, T wechselt): J Schlag, U Schwung links, O Schwung rechts, I Ausfall, K Rückhand, L Spezial, Leertaste Ausweichen, E halten Schild, F Fernkampf. Maus und Tasten des klassischen Schemas bleiben nutzbar. Belegung eigene Wahl, frei änderbar erst mit dem Optionsmenü (Meilenstein 9). Test `combat_input_modern`: W, A, S und D bewegen David in zwei Räumen im Bild in ihre Richtung, J trifft den Grunt im Blickkegel.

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
- Kampffassungen 13 bis 16 (Karte #3583): Zustand von fplguebos, Schamane, Rattengott oder Tarasque und Feuerboss, 18 (Karte #3815): fyimpboss; 21 (SIL-5982): magic weapon of a shot still in the hand and the target of homing shots; die Tode liegender Golems und der Merker "liegt" stehen in den Spielvariablen. 23 (SIL-5997): who circles his target, his limit and timers.
- Ältere Stände (bis Version 4) bleiben lesbar: die Kämpfer werden aus den Figuren neu angelegt (Gegnertyp über die Kennung aus `chartemp.sct`), Lebenspunkte bleiben.

Belegt im Test `savegame_combat_midfight`: in gno/boilarea zwei Grunts mit KI, David schlägt zu; gespeichert in Takt 42, während ein Hieb läuft und ein Grunt verletzt ist; in eine andere Session geladen ist der Zustand gleich, und 600 Takte mit denselben Befehlen bleiben in jedem Takt gleich (beide Grunts gefallen, gleiche Lebenspunkte, gleiche Trefferzähler). `savegame_exact` und `savegame_magic_in_flight` laufen mit Version 5.

## Spielablauf (`GameView`)

Das echte Spiel (`-shell`, `app/game_shell.cpp` über `GameView` in `app/game_view.cpp`) hat jetzt dieselben Kampfteile wie `-game`: Lebensbalken über Gegnern (`draw_combat_overlay`), Schwertzeiger über Gegnern (`Hover::Kind::Enemy`), Steuerschema aus den Einstellungen (`controls=classic|modern` in silver.ini, `Settings::controls`, `docs/module-ablauf.md`; `-controls` überschreibt) mit `ClassicInput` oder `ModernInput` und passendem `MagicInput`, gehaltene Tasten (`InputFrame::key_down`) für W/A/S/D, Tod der Gruppe nach Game Over (siehe Tod), Autopilot mit `-combat-bot`.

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

## Ausgelagerte Abschnitte

| Abschnitt | Datei |
|---|---|
| Endkämpfe (Karte 3293), darin apocalypse in der Luft und dragade im Flug | `docs/kampf/bosse.md` |
| Feuerdämon (Karte 3502) | `docs/kampf/bosse.md` |
| Ende eines Bosskampfs (308) | `docs/kampf/bosse.md` |
| Gegner nach einem Endgegner (133) | `docs/kampf/bosse.md` |
| fangus (Karte 3509) | `docs/kampf/bosse.md` |
| Springende Gegner, Art 14 (Karte 3583) | `docs/kampf/ki-arten.md` |
| Rend, Art 18 (Karte 3583) | `docs/kampf/ki-arten.md` |
| Eisdrache, Art 11 (Karte 3583) | `docs/kampf/ki-arten.md` |
| fplguebos, Art 12 (Karte 3583) | `docs/kampf/ki-arten.md` |
| fsamnimp, Art 13 (Karte 3583) | `docs/kampf/ki-arten.md` |
| Rattengott und Tarasque, Art 8 (Karte 3583) | `docs/kampf/ki-arten.md` |
| ffirel, Art 10 (Karte 3583) | `docs/kampf/ki-arten.md` |
| fyimpboss, Art 3 (Karte 3815) | `docs/kampf/ki-arten.md` |
| Weitere KI-Arten (Karte 3583) | `docs/kampf/ki-arten.md` |
| Spezialangriffe, Munition und automatisches Feuern (Karte 3294) | `docs/kampf/gruppen-autopilot.md` |
| Laufgruppen (Karte 3467) | `docs/kampf/gruppen-autopilot.md` |
| Gegnergeneratoren (Karte 3293) | `docs/kampf/gruppen-autopilot.md` |
| Der Autopilot im Kampf (Karte #3823) | `docs/kampf/gruppen-autopilot.md` |
