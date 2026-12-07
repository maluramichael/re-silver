# Modul Spieldaten: Figuren, Animationen, Gegenstände, Zauber, Gegner, Regeln

Stand 02.12.2026, geprüft an der GOG-Fassung 1.23 deutsch (Build 22789). Code: `engine/gamedata/` (`game_database`, `data_script`, `anim_tables`, `game_tables`, `script_refs`, `rules`), Test: `tests/test_gamedata.cpp` (Filter `gamedata`), Ansicht: `silver.exe -gamedata ...` (`app/gamedata_view.cpp`).

"Belegt" heißt: an den Dateien geprüft und im Test festgehalten (oder am Bildbeleg beurteilt, dann steht es dabei). "Vermutet" heißt: Deutung ohne Gegenprobe am Original. "Offen" heißt: Zahlen werden gelesen und mitgegeben, die Bedeutung ist unbekannt. "Eigene Regel" heißt: das Original ist nicht belegbar, die Engine legt fest, begründet mit dem Handbuch.

## Quellen

- Spieldaten: die Datenskripte `chars/anims/gen_anim.sct`, `chars/items/weapons.sct`, `chars/chartemp.sct`, `chars/charstat.sct`, `chars/damage.sct`, `chars/extra.sct`, die 182 Figurenskripte `chars/<name>/<name>.sct`, die Raumskripte unter `levels/`, `levels/global/global/global.eng` (Namen), `sprites/*.spr` (Symbole), `chars/**/*.chr` und `*.anm`/`*.an2`.
- silver-reversing-sct von nadavshemesh (Stand `b4a1a8d`, ohne Lizenz, nur gelesen, nichts ausgeführt): Namen der Spielvariablen (`docs/catalog/gamevars.md`: `item_table`, `character_templates_pp`, `general_movement_anims_table_p`, `attack_anims_table_pp`, `override_movement_anims_table`, `handle_names_p`, `valid_hero_list_p`, ...), Funktionsnamen (`functions.md`: `add_item_to_char` 6, `create_enemy` 151, `play_char_anim` 300, `set_char_lvl` 266), Kataloge `items.md`, `enemies.md`, `characters.md` als Gegenprobe, Übersetzungen `out/*.tsct` zum Verständnis. Die Tabellen liest die Engine selbst aus den Spieldateien.
- Handbuch der GOG-Fassung (`manual.pdf`, englisch, S. 1 bis 17): Angriffsarten (S. 6, 7), Spezialangriffe (S. 8), Kreismenü und Untermenüs (S. 10 bis 12), Kugeln und Zaubern (S. 13), Tränke und Phiolen (S. 16). Es nennt keine Formeln, keine Schadenswerte, keine Erfahrungspunkte.

## Weg: Datenskripte mit der VM auswerten

Die Tabellen des Spiels stehen nicht in eigenen Dateiformaten, sondern im Datenabschnitt von SCT-Dateien; Skript 0 (und bei den Figuren Skript 1) setzt Spielvariablen auf diese Daten (`gamevar item_table = var &VAR_117` in `out/weapons.tsct`). `DataScript` lädt eine solche Datei in die vorhandene VM (`engine/script/vm.h`) gegen eine `NullApi`, setzt `script_object` auf eine eigene Kennung und führt Skript 0 und 1 aus. Danach zeigen die Spielvariablen als Datenadressen in die Tabellen; die VM hat beim Laden alle Verweise 0xc0 in Adressen umgerechnet, so dass Zeiger in den Tabellen von Zahlen zu unterscheiden sind. Objektfelder (Art 4, `*character_stats_p+n`) liest `GameVars::object_field` für dieses Objekt.

Belegt (Test `gamedata_char_scripts`): alle 182 Figurenskripte laufen so ohne Ausnahme, ohne Abbruch und ohne Datenzugriff außerhalb. Laden der ganzen Datenbank dauert auf dem Entwicklungsrechner rund 340 ms.

## Schnittstelle

`engine/gamedata/game_database.h`, nur einfache Strukturen, keine Abhängigkeit von `engine/game`:

| Teil | Inhalt |
|---|---|
| `GameDatabase load_game_database(const GameData&)` | lädt alles |
| `db.character("david")` | `CharacterInfo`: Modell, Skript, `CharStats`, alle gesetzten Objektfelder, Inventar, Maße, Kennung aus `charstat.sct`, Held ja/nein, `AnimationSet`, Weg je Geh- und Laufzyklus |
| `db.item(nr)`, `db.item_by_key("S_SWORD")` | `ItemInfo`: 24 Rohwörter und die gedeuteten Felder, Text aus `global.eng`, Modell, Symbol |
| `db.spell(0..7)` | `SpellInfo`: Kosten, Schaden, Stufenwerte, Kugelbild, Geschosse, Töne |
| `db.enemy(nr)` | `EnemyType`: Eintrag aus `chartemp.sct` mit Langname, Gegenständen, KI-Wörtern, Figur |
| `db.refs` | `ScriptRefs`: feste Gegenstands-, Gegner-, Figuren- und Animationsnummern aus allen Raumskripten |
| `AnimationSet::find(AnimAction::Walk)` | erste Animation mit Datei für eine Aktion; `all(a)` alle |
| `engine/gamedata/rules.h` (`silver::rules`) | Regeln und Stellschrauben, siehe unten |

Jede Animationszuordnung trägt `source` (Herkunft, z. B. `beth.sct Überschreibung Platz 2 (Datenwort 6)`) und `evidence`.

## Figuren

245 Ordner unter `chars/` haben ein `<name>.chr` oder `<name>.sct` (ohne `anims` und `items`); 182 haben ein Figurenskript, 180 davon setzen Werte. Ordner ohne Skript sind Modelle von Gegenständen (`daveswrd`, `apple`, `key`) oder Figuren ohne Werte (`beardman`, `bird`, `brom`).

### Werte (belegt als Zuweisungen)

Skript 0 setzt Felder an `character_stats_p` (Byteversatz): `+0` 1, `LEVEL` +4, `STRENGTH` +8, `DEXTERITY` +12, `RANGED` +16, `WISDOM` +20, `CONSTITUTION` +24, `HP` +28, `MAGIC` +32, `ARMOUR_CLASS` +44, dazu +48 und +52; manche Figuren weitere Felder an `character_stats_p`, `character_movement_p`, `object_p` (`CharacterInfo::fields` enthält alle ungleich 0). Beispiele (Test): Albert STRENGTH 48, HP 30, ARMOUR_CLASS 42 (wie `out/albert.tsct`); David LEVEL 1, STRENGTH 46, DEXTERITY 34, RANGED 31, WISDOM 25, CONSTITUTION 38, HP 96, MAGIC 37, ARMOUR_CLASS 11. Namen der Felder nach silver-sct, ihre Bedeutung vermutet nach den Namen.

- +48 ist die Körperhöhe, +52 der Körperradius (belegt, Exe: Treffertest `0x484490` mit `0x493720`, Angriffsabstand `0x483aa0`). Menschen 228 und 60, Imps 150 und 30, Dämon 400, Angus 480, Drache 720. 228 ist zugleich der Weg von `walk.anm` in einem Zyklus (belegt gleich, Zusammenhang offen). Bis zu drei Trefferkugeln an Knoten (+120 bis +140, Hunde, Katzen, maim) sind nicht umgesetzt.
- `global_inventory_p` zeigt bei Gegnern auf eine leere Liste (-1); `global_selected_weapon` setzen manche Gegnerskripte auf 0 (Bär, Drache).

### Helden und Kennungen (`charstat.sct`)

`handle_names_p`: Sätze zu 7 Wörtern {Name, Bits, ?, ?, Anzeigename oder 0, zweiter Name oder 0, Zeiger} bis Name 0. Kennung = (Nummer + 1) x 65536: belegt, weil David der erste Satz ist und die Raumskripte David mit 65536 ansprechen (`engine/script/null_api.h`); die Kennungen stimmen mit silver-sct `characters.md` überein (Chiaro 131072, Vivienne 196608, Cagen 262144, Jug 327680). `valid_hero_list_p`: Sätze zu 7 Wörtern {Kennung, 5 Zahlen, -1} bis 0, belegt sechs Helden: David, Sekune, Vivienne, Chiaro, Jug, Cagen (die 5 Zahlen vermutet Lage im Rebellenlager, Handbuch S. 15). Grandad ist kein Held (Gegnereintrag `hgrandad.`, laut silver-sct "Freund, nicht spielbar").

### Maße

Aus dem CHR in Ruhelage (Knotenlagen aufsummiert, Netze an ihrem Knoten): David 231 hoch (wie `docs/module-figuren.md`), Beth 232, Jug 306, Angus 542, Dämon (`apocalyp`) 545, blauer Drache 962. Raum und Figur haben dieselben Einheiten (`docs/module-szene.md`), ein Maßstabsfaktor wird nicht gebraucht.

## Animationen je Aktion

### Allgemeine Bewegungstabelle (`gen_anim.sct`, belegt)

`general_movement_anims_table_p` zeigt auf 165 Sätze zu 5 Wörtern {Name, 0, a, b, c} bis Name 0. Der Index ist der Platz, über den Figurenskripte einzelne Animationen ersetzen (unten). Die Namen auf den Plätzen sind belegt (Test: 0 `UStand`, 2 `Walk`, 8 `Run`, 38 `DieTwist`, 106 `shldup`). Hinter den Namen stehen in der Datei Reste alter Zeichenketten (`"Walk\0fs."`), gelesen wird bis zur Null.

Aktionen (vermutet nach den Namen und den Überschreibungen; `move_slot_action` in `anim_tables.cpp`):

| Platz | Name | Aktion | Beleg für die Deutung |
|---|---|---|---|
| 0 | UStand | stehen | Beth "stdstill", Bär "dogbob", Echse "lizstand" auf 0 |
| 2, 3 | Walk, ToWalk | gehen, losgehen | Beth "bethwalk", Bär "dogwalk" auf 2 |
| 8, 9 | Run, ToRun | laufen, loslaufen | Bär "DOGRUN" auf 8 |
| 4 bis 7, 49 bis 52 | ToWalkA/C, To180A/C, Run90a ... | Wenden beim Gehen/Laufen | Bär "dwlk90a" ... |
| 53 bis 56 | Stan90a/c, Stan180a/c | drehen im Stand (a = gegen den Uhrzeigersinn, vermutet) | |
| 13, 14, 15 | DodgeB, DodgeR, DodgeL | ausweichen | Handbuch S. 7 "Dodge" |
| 16 bis 18 | RParryF, RParryR, LParryL | parieren | |
| 19 bis 24, 64 bis 67 | Dazed, HitAbove, HitFace, KnockDwn, FlipUp, HitBack, HitL, HitR | Treffer, niedergeschlagen, aufstehen | Bär "DOGHIT" auf 64 bis 67 |
| 38, 85 | DieTwist, DieBack | Tod | Bär "Dogdead", Wachen "sgdie" auf 38 |
| 39, 40, 86, 87 | REquip, RSheathe, 2Equip, 2Sheathe | Waffe ziehen/wegstecken | |
| 41, 120 bis 122 | Drink, eatl/eatr/eat | trinken, essen | Handbuch S. 11, 16 |
| 42, 43, 106 bis 108 | ShldQuip, ShldDisa, shldup/hold/down | Schild | Bär "dgtogrd/dggloop/dggup", Handbuch S. 7 "Use shield" |
| 44 bis 48, 60 bis 63 | BowBob, BowEquip, BowDisar, BowShoot, BowAim, Bow90a ... | Fernkampf mit Bogen | Handbuch S. 7 "Fire ranged weapon" |
| 127, 123 bis 126 | throw, thro90a ... | werfen (Wurfwaffen, Phiolen) | Handbuch S. 16 |
| 96, 131, 77 | fcast, areablst, magkaim | Fernzauber, Flächenzauber, zielen | Handbuch S. 13 |
| 57 bis 59 | Stand | warten (Leerlauf) | David "confused", "confused", "LookOut" |
| 84 | Stand | Kampfstand | Gegner "tarabob", "lizstand", "angbob", "wolfbob" |
| 82, 101 bis 104, 159 bis 163 | talkslow, talk15 ... | reden | |
| 97 bis 100, 105, 114, 115, 149 bis 158, 164 | confused, gstqustn, yes, no, startle, goaway, cough, madlaugh ... angry, ahem | Gesten der Bewohner | |
| 72 bis 74, 83 | unc_fall, unc_pant, unc_up, electro | bewusstlos, Stromschlag | Bär "dogelect" auf 83 |

Eine eigene Aufheben-Animation ist nicht zu erkennen (offen; "Duck" auf 33 wäre ein Kandidat).

### Angriffstabelle (`gen_anim.sct`, belegt)

`attack_anims_table_pp` zeigt auf 140 Zeiger = 5 Gruppen zu 28 Plätzen, 81 davon belegt. Ein Satz hat 10 Wörter {Code, Name, 0, w3, Knoten, von, bis, w7, w8, w9}.

- Gruppe 0: Fäuste (ULPunch, URPunch auf 0 und 1, Tritt "kiki" auf 10), Gruppe 1 nur URPunch, Gruppe 2 Schwert (RChop, RChopPP, rchp90a/c, rchp180a, lstab, HeadChop, revslice, rslc180a/c, slashup), Gruppe 3 wie 2 mit "Two"-Fassungen (RchopTwo, StabTwo, hedchop2, rslice2, rlc2180a/c), Gruppe 4 wie 2 ohne RChopPP. Welche Gruppe eine Waffe wählt, ist offen (vermutet: Gruppe 3 für die Doppelschwerter, deren Wort 5 = 2).
- Plätze 20 bis 27 in allen Gruppen: Spezialangriffe flash, fatal, cutter, dethspin, tumble, laters, 2hurrica, armaged mit Code (3 << 16) | Platz (Test). Die acht Schriftrollen (Gegenstände 24 bis 31) tragen in Wort 4 die Bits 256 << i in der Reihenfolge W_DEATH, REAPER, CLEAVER, SCYTHE, FALCON, BERSERK (8192), HURRICAN (16384), ARMAGEDD; vermutet gehört Bit 256 << i zu Platz 20 + i (passt bei HURRICAN zu "2hurrica" und ARMAGEDD zu "armaged").
- Wort 4 ist vermutet der Knoten, mit dem getroffen wird: ULPunch 23, URPunch 19, Tritt 34, alle Schwertangriffe 19, Bär 8. Dazu passt Wort 6 der Gegenstände (Waffen 19, Schilde und Bögen 23): 19 ist die Waffenhand, 23 die andere. Wörter 5 und 6 vermutet das Bildfenster des Treffers (RChop 9 bis 15).
- Fehler im Original (belegt): Platz 9 der Schwertgruppen heißt wie Platz 8 "rchp180a"; `chars/anims/rchp180c.anm` gibt es, keine Tabelle nennt sie.

Nachtrag Kampfrunde (`docs/module-kampf.md`, belegt über das Übungsskript in verdante/davhouse): Platz 12 (Code 30, HeadChop) ist der Schwung links, Platz 14 (Code 31, revslice) der Schwung rechts, 16/17 (rslc180a/c) die Übung "turn", vermutet die Rückhand des Handbuchs. Die folgende Deutung ist damit für 12, 14, 16 und 17 überholt. Aktion je Platz (vermutet nach Namen und Handbuch S. 6, 7): 0, 1 schneller Hieb ("Quick slash/jab"), 6 bis 9 Hieb mit Drehung, 10 Ausfall ("Lunge", lstab = Stoß), 12 Hieb von oben (HeadChop), 14 Rückhand ("Backslash", revslice), 16 und 17 Schwung links und rechts ("Left/Right swipe", rslc180a/c), 18 Hieb nach oben, 20 bis 27 Spezial.

### Überschreibungen in den Figurenskripten (belegt)

Skript 1 einer Figur setzt `override_movement_anims_table` auf {Liste, 0, 0}; die Liste hat Sätze zu 6 Wörtern {Name, Platz, 0, 0 oder 1, 0, 0} bis Name 0. `override_attack_anims_table` zeigt auf Sätze zu 10 Wörtern wie oben bis Code 0; bei Gegnern ist der Code (1 << 16) | Platz (Bär 1:0, 1:1, 1:10). Test: David 57 confused, 59 LookOut; Beth 0 stdstill, 2 bethwalk; Bär dogbob, Dogdead und drei eigene Angriffe.

### Auflösung Name zu Datei (vermutet)

Zuerst `chars/<figur>/<name>.anm`, dann `chars/<figur>/<name>.an2`, dann `chars/anims/<name>.anm`. Belegt ist, dass damit alle 56.556 Einträge aller Figuren eine Datei finden (994 verschiedene Dateien, alle lesbar) bis auf eine Lücke im Original: `draco.sct` setzt Platz 2 auf "dogwalk", das nur in anderen Ordnern liegt (Test). Davids 14 AN2 (revslice, headchop, lstab, rslc180a, shldup ...) ersetzen so die allgemeinen Schwertangriffe, ohne dass ein Skript sie nennt; dass das Original genau so sucht, ist vermutet (dafür spricht, dass es sonst keinen Weg zu diesen Dateien gibt).

Für Tiere und Ungeheuer lösen die nicht überschriebenen Plätze zu den allgemeinen Menschenanimationen auf (Bär mit "Skid", "RParryF"); am Bild verbiegt das das Skelett. Vermutet nutzt das Original diese Plätze für solche Figuren nie.

Gesten aus den Raumskripten: `play_char_anim` (300) und `load_anim` (183) mit festem Namen, zu dem es eine Datei im Ordner einer Figur gibt, landen in `AnimationSet::script` (73 Namen in allen Raumskripten; welche Figur der Aufruf meint, ist nur über die Lage der Datei vermutet).

### Fortbewegung

Weg von Knoten 0 entlang z vom ersten zum letzten Schlüssel, Bildzahl = letzte Bildnummer: `walk.anm` 228 in 30 Bildern (belegt, Test `gamedata_walk_speed`), `run.anm` 616 in 30 Bildern. Mit 20 Bildern je Sekunde (vermutet, `docs/module-figuren.md`) sind das 152 und 411 Einheiten je Sekunde; David ist 231 hoch.

## Gegenstände (`weapons.sct`, `item_table`)

Belegt: 122 Sätze zu 24 Wörtern bis Wort 0 = -1; die Gegenstandsnummer der Skripte ist der Index (Test: 0 F_MAGIC, 16 S_SWORD, 32 H_POTION, 48 W_SHIELD, 56 GOLD_KEY wie silver-sct `items.md`; ab Nummer 100 weicht der Katalog um eins ab, dort fehlt der Hammer 100). Alle 102 festen Gegenstandsnummern aus 725 Aufrufen in 266 Raumskripten (`add_item_to_char`, `put_item_in_position`, `get_char_item_if_equiped/_exists`, `create_item`, `load_item`; 20 Aufrufe mit nicht festem Argument) und alle Gegenstände der Gegnereinträge liegen in der Tabelle (Test).

| Wort | Inhalt | Stand |
|---|---|---|
| 0 | hohes Halbwort Kategorie (2 Kugeln, 3 Fernkampf, 4 magische Gegenstände, 6 Schilde, 7 Handwaffen, 8 Spezial, 9 Tränke, 10 Nahrung, -3 Schlüssel, -2 Rucksack/Story), niedriges laufende Nummer | Zahlen belegt, Untermenü vermutet (Handbuch S. 10 bis 12) |
| 1 | Art (1 Nahkampf, 2 Bogen/Schleuder, 3 Schild, 4 Trank, 5 Phiole, 6 Kugel, 7 magische Waffe, 8 Nahrung, 9 Beschwörung, 10 Spezial, 11 Wurfwaffe, 12 Ring, 13 Schlüssel, 14 bis 16 Story) | Zahlen belegt, Deutung nach Texten vermutet |
| 2, 3 | Bits, Zahl (Nahrung 5 bis 50, Messer 15, Äxte 35) | offen |
| 4 | Element (Kugeln 1 << n, Spezial 256 << i, Feuerschwert 1, Eisschwert 2, Blitzschwert 8, Waffen 0x200000, Hammer 0x100000) | vermutet |
| 5 | 2 bei Kugeln, Bögen, Doppelschwertern; 3 bei Handwaffen | vermutet "beidhändig" (Handbuch S. 11) |
| 6, 7 | Knoten 19 Waffe, 23 Bogen/Schild, 40 Trank; Doppelschwerter 19 und 23 | vermutet Anhängepunkt |
| 8 | Modellname: `chars/items/<name>.chr` (109 Dateien gefunden; ohne Datei die sieben Kugeln außer Feuer, `borb`, `1horn`; 4 Einträge ohne Modellnamen) | belegt |
| 9 | Schlüssel in `global.eng`, Text dort ("Kurzschwert", "Heiltrank", Windows-1252) | belegt |
| 11 | Liste bis -1 von Nummern in `extra_templates` (`extra.sct`: iceshard, icomet, acidbolt, erock1 bis 3, wandbolt, lightorb, eicerock, moonmine, thglaiv, tooth) | Zahlen belegt, "Geschossmodelle" vermutet |
| 13 | Symbol, siehe unten | belegt am Bild |
| 15 | Kurzschwert 160, Breitschwert 180, Langschwert 250 | vermutet Reichweite |
| 18 | "itemspin" (Animation am Boden, `chars/items/itemspin.anm`) | vermutet |
| 20 | Handwaffen und magische Waffen: Zeiger auf 4 Zahlen (Kurzschwert 7 5 5 10, Kriegshammer 20 11 8 8, Bastardschwert 13 10 10 25); Nahrung 20 bis 200; Heiltrank 120, Magietrank 40; Schilde 40, 80, 100, 200, 400, 800, 1600, 10000 | vermutet: Schaden je Angriffsart (Werte 1 und 2 sind bei 8 von 11 Waffen gleich, also links/rechts), geheilte Lebenspunkte (Handbuch S. 11), Schildstärke (Handbuch S. 11) |
| 21 | Waffen 1 bis 12, Schilde 2 bis 10, Tränke 3000, 1800, 2000 | offen (Tränke vermutet Dauer; `potion_upgrade_data` erhöht 3000 auf 3900 und 5460) |
| 23 | Tränke 0 bis 7 | vermutet Nummer des Tranks |

### Symbole (belegt am Bild)

Wort 13 / 2 ist ein Platz in einer Gesamtliste der Symbolblätter: 0 bis 55 `p_main.spr`, 80 bis 127 `p_pack.spr`, 180 bis 192 `c_items.spr`, 200 bis 216 `p_misc.spr`. Gegenprobe Bild für Bild: Kugeln 16 bis 30 auf p_main 8 bis 15 (Flamme, Felsbrocken, rotes Kreuz, Blitz, Eis, Säure, Licht, Sanduhr), Fernwaffen p_main 16 bis 23, Handwaffen 40 bis 47, Schriftrollen 48 bis 55, Tränke p_pack 8 bis 15, Nahrung 16 bis 23, Schilde 24 bis 31, Schlüssel 32 bis 47, Gold c_items 2, Köcher c_items 0 und 9, Karte c_items 10, Magiekugel c_items 8, Mondstab p_misc 0, Teddy p_misc 4, Zauberhorn p_misc 8; `magic_upgrade_data` nennt 402, 404, 406 = p_misc 1 bis 3 (Schriftrollen I, II, III). Bildbeleg `daten-symboltafel.png`. 108 Gegenstände haben ein Symbol, alle zeigen auf vorhandene Bilder (Test). Werte ab 65536 (Gegnerwaffen rapier, trident, impclub, nemsword) haben keins. Was die Plätze 56 bis 79 und 128 bis 179 füllt, ist offen.

## Zauber (die acht Kugeln)

Die Gegenstände 0 bis 7 sind die Kugeln Feuer, Eis, Leben, Blitz, Erde, Säure, Zeit, Licht (Texte aus `global.eng`: Feuerzauber ... Lichtzauber; Element 1 << n; Test).

- Wort 20 zeigt auf {a1, a2, a3, b1, b2, b3, Zeiger auf 3 Sätze zu 3 Zahlen} (belegt). Feuer, Eis, Blitz, Erde, Säure: 6/30/100 und 18/60/200; Leben 40/120/200 zweimal; Zeit 15/40/125 und 30/80/150; Licht 100 und 250 je Stufe. Vermutet: a = Magiekosten des Fernzaubers, b = des Flächenzaubers je Stufe (Handbuch S. 13: zwei Arten zu zaubern, drei Stufen, F1 bis F3).
- `damage.sct` (`damage_table_pp`, 69 Sätze zu 12 Wörtern, belegt): Wort 10 ist bei den Sätzen 0 bis 30 das Element einer Kugel; je Element drei Sätze unter 16 und bis zu drei ab 16, Licht je einer, Leben und Zeit keine (belegt). Unter 16 Fernzauber (belegt, `0x47c750`), ab 16 Flächenzauber (vermutet); die Wörter 0 bis 4 und die Rechnung stehen in `docs/module-kampf.md`, "Schaden von Geschossen und Zaubern" (belegt); Wörter 5 und 6 (155 345, 160 650) sehen nach Radien aus (offen). Sätze 31 bis 40 tragen die Elemente der Fernwaffen (65536 Schleuder, 131072 Bögen, 0x200000 Messer/Äxte, 1 Feuerbogen); welche Waffe welchen Satz nimmt, folgt aus der Geschossart (`docs/module-kampf.md`, "Geschosse").
- `magic_upgrade_data`: je Stufe {Symbol, 50/66/80, Faktor 1,0/1,25/1,5, 6/8/10} (Zahlen belegt, Bedeutung vermutet), `magic_orb_experience_p` zeigt auf 9 Nullen (vermutet Zähler zur Laufzeit; Handbuch S. 13: Kugeln steigen durch Benutzung).
- Effekte: Kugelbilder `sprites/<x>orb.spr` (fireorb, iceorb, lifeorb, lningorb, earthorb, acidorb, timeorb, lightorb; nach Dateinamen), Geschossmodelle aus `extra.sct` (Eis: iceshard, icomet, wandbolt, eicerock; Erde: erock1 bis 3; Säure: acidbolt; Licht: lightorb), Raumeffekte für `play_3d_fx` siehe silver-sct `3d_fx.md`. Töne: `sound/` nach Namensanfang (fire*, ice*/ib*/ic*, life*, lstr*/lbeam*/lcast*/thun*, earth*, acid*, time*/slow/fast, light*/lite*/lhtfizz), vermutet; die Zuordnung über `sfxdefs.sct` (`docs/module-ton.md`) ist offen.

## Gegner (`chartemp.sct`, `character_templates_pp`)

Belegt: die Liste hat 216 Paare {Eintrag, Langname} bis 0; Nummer = erstes Argument von `create_enemy` (151) und `create_enemy_through_door` (150), alle 136 festen Nummern aus den Raumskripten liegen darin, jeder verwendete Typ hat einen Figurenordner (Test). Die Langnamen ("grunt", "devious_grunt", "heroic_grunt", "grow_tree_golem") stehen in der Datei; silver-sct `enemies.md` gibt dieselben wieder.

Eintrag: Name mit Vorsilbe (`fsgrunt`; f Feind, n neutral, h Held, b und i andere laut silver-sct; Endzeichen `.` und `!` kommen vor), dann:

| Wort | Inhalt | Stand |
|---|---|---|
| 1 | 13 meist, 16 bei Fliegenden (Biene, Fledermaus, Flügelwicht), 18 bei "drop_"/"fall_" | Zahlen belegt, Deutung vermutet |
| 2, 3 | 140 bei "grow_", 69 bei "spin_in_", sonst -1; Zahl dazu | vermutet Erscheinungseffekt |
| ab 4 | Gegenstände als {Nummer, ausrüsten, Merker} bis -1, bei Kugeln mit viertem Wort; Merker Bit 0 = fällt beim Tod | belegt an der Exe `0x451900` (Aufruf von `add_item_to_char`) und an Hauptmann (17 1 0, 48 1 0), Bogenschütze (17 0 0, 10 1 0), Maims (83 MAGICORB, Merker 1; Handbuch S. 13: blaue Kugeln von Gegnern), Feuergeist (0 1 0 1) |
| Rest | Paare {Schlüssel, Wert} in Gruppen bis -1 | offen; Schlüssel 7 folgt den Langnamen: grunt 2, devious 3, heroic 1, cowardly 4, bezerk 0 (belegt bei Grunts, Leutnants, Hauptleuten, Hundeführern, Wichten), vermutet Angriffslust |

Werte, Modell und Animationen eines Gegners kommen aus seinem Figurenordner (`EnemyType::character`); Gegnerwerte sind niedrig (Grunt HP 15, Bär 20, Dämon 600).

## Regeln (`engine/gamedata/rules.h`)

Das Original ist nicht belegbar: das Handbuch beschreibt nur die Bedienung, die Datenskripte enthalten keine Rechnung. Die Regeln verbinden die Zahlen aus den Daten; alle Stellschrauben stehen als Konstanten in `rules.h`, Zufall kommt als Wert in [0, 1) von außen.

| Regel | Festlegung | Stand |
|---|---|---|
| Bildrate | 20 Bilder/s | vermutet (`docs/module-figuren.md`) |
| Gehen, Laufen | Weg je Zyklus / Bilder x 20: David 152 und 411 Einheiten/s; ohne Laufanimation doppelt | Weg belegt, Rest vermutet bzw. eigene Regel |
| Trefferchance | 75 % + (DEX Angreifer - DEX Verteidiger) / 2 - ARMOUR_CLASS / 4, zwischen 10 und 95 % (David gegen Grunt 86 %) | eigene Regel |
| Nahkampfschaden | Waffenwert der Angriffsart (Hieb, Rückhand, von oben: 0; Schwung links 1, rechts 2; Ausfall und Spezial 3) + STRENGTH / 10, Streuung 80 bis 120 %, Spezial x 3 (Handbuch S. 8 "devastating"), ohne Waffe 3 | Waffenwerte vermutet, Rechnung eigene Regel |
| Fernkampf | Formel der Exe aus damage.sct, RANGED und Stufe (`docs/module-kampf.md`) | belegt |
| Zauber | Formel der Exe aus damage.sct, WISDOM und Stufe; Kosten aus Wort 20 | Schaden belegt (Flächensätze vermutet), Kosten vermutet |
| Rüstung | Hiebe: Schaden x 100 / (100 + ARMOUR_CLASS); Geschosse und Zauber ohne Rüstung | eigene Regel; ohne Rüstung belegt |
| Schild | fängt Treffer ganz ab und verliert so viele Stärkepunkte; bei 0 bricht er, der Rest kommt durch | Handbuch S. 11, Stärke vermutet aus Wort 20 |
| Ausweichen | kein Schaden während der Ausweichanimation | Handbuch S. 7, eigene Regel |
| Magie | erholt sich mit 0,5 + 0,02 x WISDOM Punkten/s (David 1,0) | Handbuch S. 13 "slowly recharges", Zahlen eigene Regel |
| Lebenspunkte | keine Erholung von selbst; Nahrung und Heiltrank heilen Wort 20 | Handbuch S. 11, 16 |
| Spezial, magische Gegenstände | voll aufgeladen nach 30 und 20 s | Handbuch S. 8, 11, Zahlen eigene Regel |
| Kugelstufe | Stufe 2 nach 20, Stufe 3 nach 60 Einsätzen | Handbuch S. 13, Zahlen eigene Regel |
| Erfahrung, Aufstieg | 10 x Gegnerstufe je Sieg, Stufe n ab 100 x (n - 1) x n; je Stufe +2 auf alle Werte, HP + CONSTITUTION / 4, Magie + WISDOM / 5 | eigene Regel, siehe unten |

Erfahrung: Das Handbuch kennt keine Erfahrungspunkte der Helden. Die Raumskripte setzen Stufen selbst mit `set_char_lvl` (266): feste Stufen 1, 3, 5, 8, 12, 14, 15 in 25 Räumen (`ScriptRefs::levels`; belegt, dass die Aufrufe so dastehen; vermutet, dass das die Stufe der Helden an Stellen der Geschichte ist). Die Werte einer Stufe rechnet `rules::stats_at_level` wie die Exe (0x48bea0, belegt): je Stufe Stärke, Geschick und Weisheit mal 1,3, Fernkampf und Ausdauer mal 1,2, Leben mal 1,42 (Helden) oder 1,352 (Gegner), Rüstung mal 1,6, Magie mal 1,1 plus ein Achtel der Weisheit; Leben und Magie sind danach voll.

## Ansicht und Bildbelege

`silver.exe -data <spiel> -gamedata [all|figur|items|spells|enemies|rules|<figur>]` schreibt die Übersicht nach `silver.log`. Mit einem Figurennamen zeigt das Fenster die Figur und spielt alle Animationen ihrer Tabelle nacheinander (`-gamedata-anim-s n` Sekunden je Animation, Name, Aktion, Datei und Herkunft oben links; `-shot name-%d.bmp` schreibt je Animation ein Bild); `-gamedata-sheet [-gamedata-page n]` zeigt je 20 Animationen als Kachelbild in der Mitte ihrer Laufzeit; `items` zeigt die Symboltafel.

Bilder im Bilderordner (Entwicklungsrechner, je BMP und PNG):

| Datei | Inhalt |
|---|---|
| `daten-symboltafel` | alle 122 Gegenstände mit Symbol, Nummer, Name aus `global.eng` |
| `daten-david-animationen`, `daten-david-animationen-2` | David: stehen, gehen, laufen, eigene Animationen (confused, LookOut, die AN2-Angriffe), dann die übrigen |
| `daten-david-ablauf-0` bis `-4` | Ablauf im Fenster: UStand, Walk, Run, confused, LookOut |
| `daten-beth-animationen` | Beth mit stdstill und bethwalk aus ihrem Ordner |
| `daten-bear-animationen` | Bär mit seinen Überschreibungen (dogbob, dogwalk, DOGRUN, ddodge, Dogdead, DOGHIT, dogelect, dgtogrd) |

## Belegt, vermutet, offen

Belegt (Test oder Bild): Auswertung aller Figurenskripte über die VM; Werte und Felder der Figuren als Zuweisungen; Kennungen und sechs Helden aus `charstat.sct`; 165 Bewegungsplätze und 5 x 28 Angriffsplätze mit Namen; Aufbau der Überschreibungen; jede Tabellenanimation findet eine lesbare Datei (bis auf draco "dogwalk"); Fehler im Original auf Platz 9 der Schwertgruppen; 122 Gegenstände mit Nummer, Modell, Text, Rohwerten; Symbolzuordnung über Wort 13 / 2; alle Gegenstands- und Gegnernummern der Raumskripte in den Tabellen; 216 Gegnertypen mit Langnamen und Gegenständen; Weg von walk.anm (228 in 30 Bildern) gleich +48 der Menschen; Zahlen der Zauberkosten, Stufenfaktoren und der Schadenstabelle.

Vermutet: Bedeutung der Werte nach ihren Namen; Aktion je Platz; Reihenfolge der Dateisuche (Figurenordner vor `chars/anims`); Waffenhand Knoten 19; Schaden je Angriffsart aus Wort 20; Schildstärke, Heilwerte, Reichweite; Zauberkosten und -schaden; Kategorien als Untermenüs; Erscheinungseffekte und KI-Stufe der Gegner; 20 Bilder/s; Töne der Kugeln nach Dateinamen.

Offen: welche Angriffsgruppe zu welcher Waffe gehört; Wörter 2, 3, 12, 21 der Gegenstände; Wörter 0 und 5 bis 11 der Schadenstabelle und ihre Zuordnung zu den Fernwaffen; Bedeutung der Stufenwerte der Kugeln und von `magic_upgrade_data` Wort 1 und 3; KI-Wörter der Gegner außer Schlüssel 7; Plätze 56 bis 79 und 128 bis 179 der Symbolliste; Aufheben-Animation; wie das Original Treffer, Schaden, Erholung und Aufstieg wirklich rechnet (alle Formeln oben sind eigene Regeln).
