# Modul Kampf (Meilenstein 4)

Stand 02.12.2026, GOG-Fassung 1.23 deutsch. Der Kampf gehört zur Spiellogik (`engine/game`, ohne Fenster, deterministisch): Angriffe als `Command::Action` mit Animation aus den Spieldaten, Trefferzeitpunkt und Treffergeometrie, Schaden über `engine/gamedata/rules.h`, Schild, Ausweichen, Treffer- und Todesanimation, Töne, Gegner-KI und mitkämpfende Gefährten, Tod von Gegnern, Helden und Gruppe. Dazu die Figuren aus `engine/gamedata` im Spielkern (statt der vorläufigen Heuristik) und der Übungskampf in `verdante/davhouse` bis zu seinem Skriptende.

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
| `engine/game/animation_set.*` | `CharacterLibrary` nimmt Modell, Bewegung, Werte und Figurnummer aus `engine/gamedata` (Rückfall: Heuristik) |
| `app/game_combat.h/.cpp` | Waffe und Schild an der Figur, Lebensbalken über Gegnern, Platzhalter-Signale, Autopilot `-combat-bot` |

Haken in gemeinsamen Dateien (klein, abgegrenzt): `sinks.h` (`CombatSink` erweitert, `AudioSink::play_named`), `command.h` (`Action::Ranged`, `has_point`), `game_session.*` (Kampffelder an `Actor`, `CombatSystem` als Freund und Besitz der Session, Aufrufe in Takt, Raumwechsel, Figur anlegen, `input_system()`), `game_api_impl.*` (Kampfabschnitt, `unhandled` an `CombatSink::script_call`, Tote zählen nicht in `get_char_handle`, `fn_25`, Dialog-Platzhalter `fn_109` und `resume_conversation`), `input.*` (Gestenzustand, `Hover::Kind::Enemy`, `InputFrame::key_down`), `app/game_app.cpp` (Optionen, Eingabeskript, Ton, Anhänge, Overlay, Zeiger).

`GameSession` legt das `CombatSystem` selbst an, wenn kein `CombatSink` übergeben wird; ein Test kann eine abgeleitete Fassung übergeben. Alle Skriptfunktionen ohne eigene Methode in `GameApiImpl` gehen erst an `CombatSink::script_call`, dann an `NullApi`. Überschreibt ein anderer Baustein später eine dieser Funktionen in `GameApiImpl` (zum Beispiel `get_char_item_if_equiped` die Gegenstände), gilt automatisch dessen Fassung.

## Figuren aus den Spieldaten

`CharacterLibrary::get` füllt `game::AnimationSet` jetzt aus `GameDatabase::character(Ordner)`: Modell, Bewegungsplätze 0, 2 und 8 (mit den Überschreibungen der Figur und der Dateisuche im Figurenordner), HP und MAGIC, Figurnummer aus `charstat.sct`, Fortbewegung je Bild aus dem Weg eines Zyklus. Die Datenbank wird je Spielverzeichnis einmal im Prozess geladen (rund 340 ms) und von allen Sessions geteilt. Die Heuristik aus der dritten Runde bleibt Rückfall für Kennungen ohne Eintrag (`provisional = true`).

Belegt (Test `combat_data`):
- David kommt aus den Spieldaten, Figurnummer 65536, HP 96.
- Gegner sind sichtbar: `create_enemy(98, ...)` in davhouse act1 ergibt `hgrandad.` mit `chars/grandad/grandad.chr` und der Figurnummer 393216 aus `charstat.sct`.
- Figurnummer eines Gegners = Nummer aus `charstat.sct` + zweites Argument von `create_enemy`. Beleg: davhouse act2 legt die Grunts mit `create_enemy(156, 0..3, ...)` an und wartet am Ende auf `!is_char_handle_in_level(4128768) && !is_char_handle_in_level(4128771)`; `sgrunt` hat 4128768 = 63 << 16, die beiden Nummern gehören zu den Grunts mit id 0 und 3, genau den zweien, die nach Fuges Abgang übrig bleiben.
- Der Bewohner im Spielkern-Test `game_room_scripts` (Hauswart in gno/boilintr) wird mit dem Dialog-Platzhalter nach 100 Takten fertig und schickt David hinaus; der Test prüft deshalb nach 60 Takten.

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
4. Treffergeometrie (eigene Regel): Reichweite = Arm 70 (David ist 143 breit; größere Figuren entsprechend mehr) + Waffe (Wort 15, Kurzschwert 160; ohne Wort 15 120, ohne Waffe 30), gemessen bis zum Rand des Ziels (halbe Breite oder Tiefe aus dem Modell). Winkel relativ zur Blickrichtung (+ = links, bei Blick nach +z liegt links +x, David hat LFoot bei +x): schneller Hieb ±50, Ausfall ±30 mit 1,35-facher Reichweite, Schwung links -30 bis +110, Schwung rechts -110 bis +30, Drehhieb hinten (|Winkel| ab 100), Spezial rundum mit 1,2-facher Reichweite. Höhenunterschied höchstens 200. Körper an Körper trifft jeder Hieb. Ein Hieb trifft alle Feinde im Bereich.
5. Trefferchance und Schaden aus `rules.h`: `hit_chance` (75 % + DEX-Unterschied / 2 - Rüstung / 4), `melee_damage` (Waffenwert der Angriffsart + STR / 10, Streuung 80 bis 120 %), `apply_armour`. Beispiel belegt im Test: David gegen Grunt, Kurzschwert 7 + 46/10, Rüstung 6: 10 Schaden.
6. Abwehr: während der Ausweichanimation kein Schaden (Handbuch S. 7, eigene Regel); Schild oben und Angreifer vor dem Verteidiger (±90 Grad): `shield_absorb`, der Schild verliert Stärkepunkte (Holzschild 40), bei 0 zerbricht er (Handbuch S. 11).
7. Treffer: Lebenspunkte im Objektfeld `character_stats_p` + 28 (so wirken Zuweisungen wie `gamevar HP = int 8` in aftastep), `character_combat_p` + 60 = 1, Trefferanimation nach Richtung (21 HitFace vorn, 65 HitBack, 66 HitL, 67 HitR; vermutet nach den Namen), Töne.
8. Drehhiebe (16, 17) enden mit der Figur 180 Grad gedreht (eigene Wahl nach den Namen; die Darstellung dreht Knoten 0 nicht mit, ob die Animation selbst die Drehung trägt, ist offen).

### Seiten und Übungskampf

`set_char_type` (15) setzt die Seite. Belegte Werte: 8 Feinde (burntedg, metleft), 131072 vorher friedlich (outertav, libarea1), 4 David nach dem Übungskampf, 0x04000008 Großvater und 0x04000004 David im Übungskampf, 0x00620004 Großvater danach. Deutung (vermutet): Bit 8 Feind, Bit 4 Held oder Verbündeter, 131072 neutral, 0x04000000 Übung. Eigene Regel: im Übungskampf (beide mit 0x04000000) fallen die Lebenspunkte nicht unter 1. Ohne Typ: Helden der Gruppe Heldenseite, Gegner mit Vorsilbe `f` Feinde, alle anderen neutral (der Großvater `hgrandad.` ist bis zum Übungskampf kein Feind).

## Skriptfunktionen

| Nr | Name (silver-sct) | Umsetzung | Stand |
|---|---|---|---|
| 13 | `char_play_attack_anim(Figur, Code, Lage, ?)` | Angriff mit diesem Code in Richtung der Lage, trifft nur Feinde | Code belegt, Rest vermutet |
| 15 | `set_char_type(Figur, Typ)` | Seite, siehe oben | Werte belegt, Bits vermutet |
| 19 | `func_13` | ausweichen | vermutet: davhouse zeigt es vor dem Hinweis "dodge", vivinsid an David |
| 47 | `func_2f` | Schild 1,5 s heben | vermutet: Vorführung act1, vivinsid |
| 55 | `func_37(Figur, Zustand)` | 3 Angriff, 24 Schild, 26 Ausweichen, 13 normal | 3/24/26 belegt, 13 vermutet (Anfangszustand von `create_char`), 6 offen |
| 92 | `func_5c(Figur)` | 1, wenn keine Einmal-Animation und kein Kampfzug läuft | vermutet (133 Aufrufe, wartet nach `play_char_anim` und nach Davids Übungshieb) |
| 210 | `func_d2()` | nichts | offen |
| 214 | `func_d6(Figur)` | Angriff beenden | vermutet: Ende des Übungskampfs, vor `char_walk_to` des Großvaters |
| 1 | `func_1(Figur, -1)` | Figur hält still (KI aus) | vermutet: direkt nach `create_enemy` für Großvater, Fuge und Grunts; andere Werte (8192, 1, 4) offen |
| 2 | `func_2(Figur)` | KI an, sucht im ganzen Raum | vermutet: die zwei übrigen Grunts greifen danach an |
| 67 | `kill_char` | Tod mit Todesanimation | vermutet |
| 72 | `freeze_enemy` | KI aus | vermutet (aftastep: Leutnants warten auf das Skript) |
| 81, 263 | `set_char_template`, `play_char_ai_script` | KI an | vermutet: swamp7 friert die Sumpfwesen ein und weckt sie mit diesen beiden, wenn David einen Bereich betritt; die KI-Tabelle von 263 ist offen |
| 129 | `get_num_of_enemies` | lebende Feinde | vermutet |
| 150, 151 | `create_enemy(_through_door)` | Figur aus `chartemp.sct`, Ausrüstung, Figurnummer | belegt (oben) |
| 174 | `get_char_item_if_equiped` | aus der Kampfausrüstung | Platzhalter bis zum Gegenstände-Baustein |
| 199 | `char_attack(src, dest)` | festes Ziel, auch ohne KI und gegen Nichtfeinde | vermutet (davhouse Übungskampf) |
| 266 | `set_char_lvl` | `rules::level_up` bis zur Stufe | eigene Regel |
| 25 | `func_19(Figur, Ziel)` | zum Ziel gehen, 120 davor stehen | vermutet: davhouse wartet danach mit `is_char_at_pos(..., 300)` |
| 109, 223 | `func_6d`, `resume_conversation` | Platzhalter: Nummer der zuletzt erreichten Unterbrechung BREAKn | Dialog-Baustein ersetzt das; Beleg: `grafug` hat BREAK1, BREAK2, ..., das Skript wartet nach `start_dialog` auf 1, nach jedem `resume_conversation` auf 2, 3, 4 |

Nicht umgesetzt: die Bereichsprüfungen `func_d1`/`func_8a` (wecken in swamp7 die Sumpfwesen; ohne sie wachen angehaltene Feinde erst auf, wenn sie getroffen werden, eigene Regel), Gegnergeneratoren `run_enemy_generator` (164) und `run_wandering_generator` (165), `fn_23` (func_17, vermutet "drehe dich zu"), Fallenlassen von Gegenständen (`EnemyItem::dropped`).

## Grundwaffe und Ausrüstung

Skript 0 von David, Großvater, Sekune und Vivienne ruft `fn_84(script_object, 16)`, Jug `fn_84(script_object, 20)` (belegt, Erhebung über die Übersetzungen; die Engine liest den Aufruf selbst mit einer eigenen VM und `set_trace`). Vermutet: die Waffe, die die Figur von Haus aus führt. Bis es Ausrüstung über das Kreismenü gibt (Gegenstände-Baustein), gilt sie als ausgerüstet; davhouse act2 fragt mit `get_char_item_if_equiped(David, 16)` nach genau diesem Kurzschwert. Gegner rüsten die Gegenstände aus `chartemp.sct` mit "ausgerüstet" = 1 aus. Schnittstelle für den Gegenstände-Baustein: `CombatSystem::equip(Figur, Gegenstand)` und `unequip`.

Darstellung: Waffe an Knoten 39, Schild an Knoten 41 (`docs/module-szene.md`, vermutet), Modell aus `ItemInfo::model`.

## KI

Jede Figur außer dem primären Helden entscheidet alle 4 Takte (0,2 s), solange keine Skriptanimation läuft und sie nicht durch einen Ausgang geht:

- Ziel: festes Ziel aus `char_attack`, sonst das bisherige, sonst der nächste Feind. Feinde bemerken Helden in 1.200 Einheiten; freigelassen (`fn_2`) oder getroffen suchen sie im ganzen Raum. Gefährten und Verbündete greifen Feinde in 900 Einheiten an, aber nur solche, die selbst handeln (nicht durch `fn_1`/`freeze_enemy` angehalten), damit sie keine Zwischenszene stören.
- Annähern bis 80 % der Reichweite (ab 600 laufend), neuer Weg alle 10 Takte. Während des Kampfs (`Actor::engaged`) folgen Gefährten nicht dem primären Helden, Streifen ruhen.
- In Reichweite: zum Ziel drehen; läuft gegen die Figur ein Angriff, der noch nicht getroffen hat, wehrt sie mit einer Wahrscheinlichkeit ab (Schild, sonst ausweichen); sonst Angriff (50 % schneller Hieb, 15 % Ausfall, je 15 bis 20 % Schwung rechts und links) und danach eine Pause.
- Rückzug: Feinde mit wenig Lebenspunkten laufen 500 Einheiten weg und kehren nach 2 s zurück.
- Fernkampf mit ausgerüsteter Fernwaffe ab 350 Abstand (BowShoot, Schuss bei 60 % der Animation, Grundschaden 6).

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
- Held: Todesanimation, `CombatSystem::on_hero_died`; war er primär, wird der nächste lebende Held primär (eigene Wahl). Alle Helden tot: `on_party_dead` und `party_dead()`. Die Ansicht `-game` hängt Platzhalter an, die ins Log schreiben (`app/game_combat.cpp`); der Spielablauf (`app/game_shell`) soll sie ersetzen.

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

`silver.exe -game -controls modern`. W/A/S/D bewegt relativ zur Raumkamera (Achsen `right` und `forward` aus PAK-Abschnitt 5 in die Bodenebene gelegt, `Command::MoveDir`, Gleiten über `NavMesh::slide`), Umschalt rennt; Hineinlaufen in eine Ausgangsschwelle (90 Einheiten) geht hinaus. Aktionstasten mit automatischem Ziel (nächster Feind im Kegel ±70 Grad bis 700, T wechselt): J Schlag, U Schwung links, O Schwung rechts, I Ausfall, K Rückhand, L Spezial, Leertaste Ausweichen, E halten Schild, F Fernkampf. Maus und Tasten des klassischen Schemas bleiben nutzbar. Belegung eigene Wahl, frei änderbar erst mit dem Optionsmenü (Meilenstein 9). Test `combat_input_modern`: W bewegt David im Bild nach oben, J trifft den Grunt im Blickkegel.

### Eingabesystem

davhouse setzt `set_input_system(1)` genau dann, wenn der Spieler handeln soll, und 2 in Zwischenszenen. Ob 2 die Eingabe im Original sperrt, ist offen; der Kern sperrt nicht (`GameSession::input_system()` zum Lesen). Test-Spieler und Autopilot greifen bei 2 nicht an.

## Übungskampf in verdante/davhouse

Belegt im Test `combat_training_davhouse` (deterministisch, zwei Läufe gleich): neues Spiel, act1 (Großvater: "geh ins Haus und hol dein Schwert", `s_dvdhur`), David geht ins Haus (Ausgang 2) und zurück, davhouse steht auf `room_state` 2. Der Test-Spieler antwortet auf jeden Hinweis mit der verlangten Aktion; das Skript lobt alle sechs Übungen (`E_DvdWel`, `L_DvdWel`, `R_DvdWel`, `S_DvdWel`, `T_DvdWel`, `D_DvdWel`), startet den Übungskampf (`S_DvdPra`, `char_attack(Großvater, David)`), beendet ihn nach fünf Treffern zusammen (`N_DvdJen`: David führt), Jennifer geht Wäsche waschen, Fuge erscheint (`grafug`) und nimmt Jennifer mit, zwei Grunts bleiben und greifen an. David und der Großvater (jetzt Verbündeter mit KI) erschlagen sie; das Skript setzt `room_state` 3 und öffnet Ausgang 0. Nach 2.665 Takten (rund 2:13 min) ist das Skriptende erreicht, David überlebt, genau zwei Figuren sterben.

Was dafür außer dem Kampf nötig war und als Platzhalter oder Vermutung drinsteht: Dialoge gelten als sofort beendet (`fn_109`, `resume_conversation`), das Kurzschwert als ausgerüstet (`fn_84`), `fn_25` (zum Großvater laufen), `fn_92` (Animation beendet).

Ohne Hand spielbar mit `silver.exe -game -combat-bot`: der Autopilot (`app/game_combat.cpp`) spielt wie der Test.

## Für den Spielstand

Dauerhafter Kampfzustand, den `SaveAccess` beim Zusammenführen aufnehmen soll (alles einfache Zahlen; `Fighter::info` ergibt sich aus der Figur neu):

- Je Figur (`Actor`): `hp`, `hp_max`, `mp`, `mp_max`, `shield`, `shield_max`, `dead`, `hold`, `engaged`.
- Je Figur (`Fighter` in `CombatSystem`): `enemy_type`, `prefix`, `ai_level`, `type`, `ai`, `alarmed`, `forced`, `target`, `weapon`, `shield`, `ranged`, `hp_max`, `mp_max`, `mp`, `phase`, `phase_start`, `phase_frames`, `code`, `kind`, `hit_frame`, `hit_done`, `reach`, `arc_min`, `arc_max`, `victim`, `shield_until`, `next_think`, `cooldown_until`, `repath_at`, `retreat_until`, `dead_at`, `pending_action`, `pending_target`, `pending_until`, `hits_taken`, `hits_dealt`.
- `CombatSystem`: `rng_` (Zufall), `party_dead_`; der Zwischenspeicher `default_weapons_` muss nicht mit.
- In den Spielvariablen (schon im Spielstand, wenn `GameVars` gespeichert wird): Werte `character_stats_p` + 4 bis + 44 und `character_combat_p` + 44 und + 60 je Figur.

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

## Belegt, vermutet, offen

Belegt: Angriffscodes 28 bis 31 und 16/17 mit Plätzen und Übungen; `fn_55`-Zustände 3, 24, 26; `character_combat_p` + 44 (letzter Angriff) und + 60 (getroffen); Figurnummer der Gegner = charstat + id; Gegner aus `chartemp.sct` sichtbar; `fn_84` in den Heldenskripten; der Übungskampf läuft mit diesen Bausteinen bis zu seinem Skriptende und öffnet Ausgang 0; Determinismus.

Vermutet: Trefferbild aus Wort 5 (Gegenprobe am Schwertknoten); Bedeutung der Typ-Bits; Rückhand = Drehhieb; Bedeutung von `fn_1`, `fn_2`, `fn_19`, `fn_25`, `fn_47`, `fn_92`, `fn_214`, `freeze_enemy`, `char_attack`; Trefferanimationen nach Richtung; Töne nach Dateinamen; Waffe an Knoten 39.

Eigene Regeln: Reichweiten und Winkel, alle Formeln aus `rules.h`, KI-Zahlen, Übungskampf nicht tödlich, Liegezeit, Gestenschwellen, moderne Belegung.

Offen: Gruppe der Angriffstabelle je Waffe; Wörter 3, 7 bis 9 der Angriffssätze; `fn_55` Zustände 6 und 13; `fn_210`; `play_char_ai_script` und die KI-Tabellen der Gegner außer Schlüssel 7; Gegnergeneratoren; Abstand zwischen Figuren; ob das Eingabesystem 2 sperrt; ob Leichen liegen bleiben; Spezialangriffe und Fernwaffen in der Hand der Helden (Gegenstände-Baustein); Lauf auf dem XP-Testrechner (in der Werkstatt).
