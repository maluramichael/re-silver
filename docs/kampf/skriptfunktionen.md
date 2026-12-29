# Kampf: Skriptfunktionen

Ausgelagert aus `docs/module-kampf.md`.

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
