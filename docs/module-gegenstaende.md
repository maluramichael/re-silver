# Modul Gegenstände: Rucksack, Ausrüstung, Gegenstände im Raum, Schlösser, Handel

Stand 02.12.2026, GOG-Fassung 1.23 deutsch. Die Gegenstände der Spiellogik: Skriptfunktionen der Gruppe Gegenstand, Rucksack und Ausrüstung je Held, Gegenstände am Boden und bei Figuren, Gold und Munition, verschlossene Türen, Händler, Zustand für den Spielstand. Dazu die Oberfläche im Spiel (Kreismenü, Inventar, Handelsfenster, Handzeiger, Modelle am Boden und in der Hand). Test `tests/test_items.cpp` (Filter `items_`).

"Belegt" heißt: an den Spieldaten oder den Skripten geprüft, steht im Test. "Vermutet" heißt: Deutung ohne Gegenprobe am Original. "Eigene Regel" heißt: nicht belegbar, im Handbuch begründete Festlegung. "Offen" heißt: unbekannt.

## Quellen

- Spieldaten: `chars/items/weapons.sct` (`item_table`, `ammo_list_p`), `chars/door_key.sct` (`door_key_table_p`), Raumskripte, Figurenmodelle.
- silver-reversing-sct (ohne Lizenz, nur gelesen): `docs/catalog/functions.md`, `func_refs/*.md` der Funktionen 6, 48, 96, 97, 154, 174, 175, 176, 181, 182, 184, 202, 229, 247, 249, 253, `gamevars.md` (`door_key_table_p`, `universal_inventory_p`, `items_bought`, `open_all_doors`), `items.md`, die Übersetzungen `out/davhouse.tsct`, `davinner.tsct`, `boilintr.tsct`, `boilarea.tsct`, `screen3.tsct`, `adesew02.tsct`, `adesew11.tsct`, `swamp2.tsct`, `gnolast.tsct`, `exbarrac.tsct`, `door_key.tsct`, `weapons.tsct` zum Verständnis. Nichts übernommen, nichts ausgeführt.
- Handbuch (`manual.pdf`): S. 9 (Aufheben, Truhen, Schlösser, Story-Gegenstände), S. 10 bis 13 (Kreismenü, Untermenüs, Kugeln), S. 14 (Schnelltasten), S. 16 (Händler, Tränke und Phiolen).
- Erhebungen mit Python über silver-sct `out/*.tsct` (Skripte im Scratchpad, nicht im Repo): alle 563 `add_item_to_char`-Aufrufe nach Argumenten ausgezählt.

## Aufbau

| Datei | Inhalt |
|---|---|
| `engine/game/items_state.h/.cpp` | `ItemsState`: alle Gegenstände (`ItemInstance`), Gold, Munition, aufgeschlossene Türen, aufgehobene Fundorte, Trankwirkungen; `write`/`read` (Binärform mit Kennung "ITEM" und Fassung 1), `hash` |
| `engine/game/items_data.h/.cpp` | `ItemsData`: Schlösser aus `door_key.sct`, Munitionsarten aus `ammo_list_p` (mit der VM gelesen wie engine/gamedata) |
| `engine/game/items_system.h/.cpp` | `ItemSystem : ItemSink`: Skriptfunktionen, Handlungen (geben, benutzen, ausrüsten, tauschen, ablegen, aufheben, Truhe öffnen, aufschließen, kaufen), Takt |
| `engine/game/items_view.h/.cpp` | `fill_item_view`: Gegenstände in `ui::PartyView` für Kreismenü, Inventar und HUD |
| `app/game_items_ui.h/.cpp` | `GameItemsUi`: Eingabe und Darstellung im Fenster |

Haken in gemeinsamen Dateien (klein und abgegrenzt):

- `engine/game/sinks.h`: `ItemSink` bekommt `item_call` (mit Rückgabe), `tick`, `exit_locked`; die alte `item_event` entfällt (nur game_api_impl rief sie).
- `engine/game/game_api_impl.h/.cpp`: die 16 Funktionen der Gruppe gehen über `item()` an die Senke; bedient sie nicht, zählt der Aufruf wie bisher als Platzhalter.
- `engine/game/game_session.h/.cpp`: `mutable_actor()` (Leben, Magie, Animation beim Essen, Trinken, Aufheben), `sinks_.items->tick()` am Ende des Takts, `exit_blocked` fragt `exit_locked`.
- `app/game_view.cpp`: `ItemSystem` als Senke, `items.new_game()` vor dem neuen Spiel, Schalter `-item`, `-equip`, `-gold`, `-drop`, `GameItemsUi` vor HUD und Eingabeschema, Anhänge und Bodenmodelle in `GameRenderer::draw`, Overlays und Mauszeiger.

`ItemSystem` ist deterministisch und ohne Fenster: kein Zufall, Zeit nur in Takten. Anders als die übrigen Senken bestimmt es den Skriptablauf mit (Rückgaben von `create_item` usw.), darum lebt es in `engine/game`.

## Gegenstand, Ort, Kennung

Ein Gegenstand (`ItemInstance`) hat eine Kennung für die Skripte (`kItemBase` 0x00b00000 + n, eigene Wahl zwischen NullApi und Figuren), die Gegenstandsnummer (Index in `item_table`, `docs/module-spieldaten.md`), Menge, Ort und Zustand. Orte: im Rucksack eines Helden (Schlüssel = Ordner der Figur, "david", bleibt über Räume und Spielstände gleich), bei einer Figur im Raum (Händler, Gegner, Truhe; Kennung der Figur), am Boden eines Raums ("gebiet/raum" und Lage), verbraucht. Verbrauchte bleiben in der Liste, damit Kennungen nie doppelt vergeben werden.

Stapel (eigene Regel nach Handbuch S. 11 "the amount you are carrying"): Nahrung, Tränke, Phiolen und die blaue Magiekugel stapeln sich je Held. Gold (85) und Köcher (108, 109) sind keine Gegenstände im Rucksack, sondern Vorrat der Gruppe (Handbuch S. 12: Gold und Pfeile im Inventar). Wurfwaffen (Messer 9, Äxte 12, Bomben 13) liegen einmal im Rucksack, die Menge zählt als Munition.

## Skriptfunktionen

| Nr | Name (Katalog) | Umsetzung | Beleg |
|---|---|---|---|
| 6 | `add_item_to_char(Figur, Nummer, Merker, ausrüsten)` | Held: in seinen Rucksack; andere Figur: bei ihr. Rückgabe Kennung. Merker: Bit 0 = fällt beim Tod, hohes Halbwort = Menge; viertes Argument ungleich 0 = ausrüsten | Belegt an der Exe (`0x48daa0`, `0x48cba0`: das vierte Argument rüstet aus, das dritte steht in `Stück+0x16c`; `0x50ee10` wirft beim Tod ab, was dort Bit 0 hat). Menge belegt: alle 47 Aufrufe mit Gold (85) tragen im hohen Halbwort 5, 15, 25, 50, 100, 125, 200, 300 |
| 48 | `create_item(Nummer)` | Stück dieser Art im Rucksack der Gruppe, sonst 0. Legt nichts an | belegt im Ablauf: adesew02 `valve = create_item(98); if(valve != 0)`, das Ventil liegt in adesew01 per `put_item_in_position`; davhouse fragt `if(create_item(16))` und dann `get_char_item_if_equiped`. Der Katalogname führt in die Irre |
| 96 | `fn_96(Figur, Gegenstand)` | ablegen | vermutet: gnolast und moss rufen es direkt vor dem Abgeben (182, 181) |
| 97 | `char_remove_magic_and_weapons(Figur)` | Handwaffe, Fernwaffe, Kugel, magischer Gegenstand abgelegt (bleiben im Rucksack) | Name nach Katalog, "ablegen statt wegnehmen" vermutet |
| 154 | `put_item_in_position(Lage, Nummer, a, Menge)` | legt in den Raum, Rückgabe Kennung; derselbe Gegenstand an derselben Stelle wird nicht doppelt gelegt; ein dort aufgehobener kommt nicht wieder (eigene Regel, `ItemsState::taken`) | Menge im hohen Halbwort von Argument 4 belegt (swamp2: 0x01F40201 = 500 Gold) |
| 174 | `get_char_item_if_equiped(Figur, Nummer)` | Kennung, wenn die Figur die Art ausgerüstet hat | davhouse, gnolast, moss |
| 175 | `fn_175(Nummer)` | Stück dieser Art am Boden des Raums, sonst 0 | vermutet nach swamp2 (holt den Goldbeutel aus dem Raum oder legt ihn), screen7, mill1 (wartet, bis Kugel 3 da und dann weg ist) |
| 176 | `get_char_item_if_exists(Figur, Nummer)` | Held: im Rucksack der ganzen Gruppe (vermutet, Handbuch S. 12 "items that the party is carrying"); andere Figur: bei ihr | burntedg (Stadtschlüssel), h_campbt |
| 181 | `remove_item_from_pie(Gegenstand)` | eins aus dem Rucksack nehmen | adesew02 (Ventil benutzt), moss (Teddy abgegeben), wiztower |
| 182 | `fn_182(Figur, Gegenstand)` | der Figur abnehmen | vermutet: gnolast nimmt dem Großvater das Schwert, bevor `remove_char` ihn entfernt; cld_rd_3 und river geben Story-Gegenstände ab |
| 184 | `load_item(Nummer)` | bedient ohne Wirkung (Modelle lädt die Darstellung bei Bedarf) | 78 Aufrufe, fast nur Gegnerwaffen |
| 202 | `fn_202(Figur, Gegenstand, 0)` | Figur nimmt den Gegenstand vom Boden | vermutet: h_oracle, ice_tomb (Kugel, die `put_item_in_position` hinlegte), secret |
| 229 | `toggle_or_use_char_item(Figur, Gegenstand)` | Held: benutzen wie im Kreismenü; andere Figur: ausrüsten umschalten | Name nach Katalog |
| 247 | `fn_247(Kugel, Stufe)` | Stufe der Kugel setzen | vermutet: Blitz mit 1 und 2 in s_throne, teleroom |
| 249 | `fn_249(Gegenstand, 100)` | Gegenstand oben rechts zeigen (Handbuch S. 9), Dauer in Takten | vermutet: folgt in allen 11 Aufrufen direkt auf ein Geben |
| 253 | `char_unequip_item(Figur, Gegenstand)` | legt den ausgerüsteten Gegenstand ab (Karte 3295) | vermutet nach Namen und dem Warten auf `!get_char_item_if_equiped` |
| 299 | `fn_299(Figur, &Linie)` | steht die Figur jenseits der Linie | belegt `0x495290` |
| 134, 272 | `get_party_gold()`, `set_party_gold(Gold)` | Gold der Gruppe lesen und setzen (Karte 3295) | belegt an dockside: unter 300 "heroes have no money", sonst "go to deadgate", Abzug über `set_party_gold(get_party_gold() - 300)`; Test `items_ferry_to_deadgate` |

Wenn eine Figur nicht auflösbar ist und das Argument 0 lautet (`gamevar control_char_p` ohne Wert), gilt der gesteuerte Held (eigene Wahl).

Lauf über jeden vierten Raum (70 Räume je 10 Takte, Test `items_rooms`): keine Ausnahme, keine Gegenstandsfunktion als Platzhalter; 13 Räume legen Gegenstände hin, in 44 tragen Figuren welche.

## Neues Spiel

David beginnt mit leerem Rucksack. Kurzschwert (16) und Holzschild (48) liegen in der Truhe in Davids Haus: `verdante/davinner` setzt vor `create_char("btreasure")` die Variable `global_inventory_p` auf {16, 1, 48, 1, -1}. Belegt an der Exe (GOG 1.23): `create_char` (`0x48a4e0`) gibt der neuen Figur über `0x48d350` die Paare {Gegenstand, Menge << 16 | Merker} dieser Liste wie `add_item_to_char` und leert die Variable. So füllen auch gnolast, inwiztow, liblink, mill1, palace17, palace23, room2 und room3 ihre Truhen. Paare mit Merker 0x20 und die Grundwaffe aus `chars/david.sct` (Funktion 84, `0x49da30`) gelten nur, wenn `DAT_006e5140` gesetzt ist; die einzigen Schreibzugriffe darauf setzen es kurz auf 0 und stellen es wieder her (`0x50e800`), der Anfangswert ist 0. Die frühere eigene Regel (`ItemSystem::new_game` gibt David Schwert und Schild) ist damit entfallen; davhouse act1 nahm das Schwert beim Verlassen ohnehin wieder weg (`remove_item_from_pie`). Das Handbuch S. 10 erklärt das Kreismenü am Beispiel "equip the short sword and wooden shield".

## Ausrüsten, Benutzen, Tausch

Plätze nach der Kategorie (Wort 0 hohes Halbwort): 2 Kugel, 3 Fernwaffe, 4 magischer Gegenstand, 6 Schild, 7 Handwaffe, 8 Spezial; Phiolen als Fernwaffe (Handbuch S. 16: ausrüsten und werfen), Gegnerwaffen (Art 1 ohne Kategorie 7) als Handwaffe. Je Platz eins.

- Handbuch S. 11: Schilde nicht zusammen mit Fernwaffen oder Kugeln (beide Hände). Umgesetzt: Fernwaffe, Kugel oder beidhändige Waffe (Wort 5 = 2, Doppelschwerter; vermutet) legen den Schild ab und umgekehrt (Test `items_equip`).
- In der Hand ist die zuletzt gezogene Waffe (Handwaffe, Fernwaffe, Kugel; magische Waffen sind Handwaffen); Tasten 7, 8, 9 wählen die letzte Waffe, Magie, Fernwaffe (Handbuch S. 14, Deutung als "in die Hand nehmen" eigene Wahl).
- Benutzen (Kreismenü, Inventar, Skript 229): Nahrung essen, Trank trinken, sonst ausrüsten oder, wenn schon ausgerüstet, ablegen. Gehört das Stück einem anderen Helden, wechselt es zum Benutzer (Tausch; Kugeln gibt es nur einmal, Handbuch S. 11). Im Inventar gibt Ziehen auf ein Porträt den Gegenstand ab, Ziehen nach oben über die Spalten hinaus legt ihn vor dem Helden ab.
- Nahrung und Heiltrank heilen Wort 20 (`rules::heal_amount`, vermutet, `docs/module-spieldaten.md`), höchstens bis zum Maximum; Magietrank (33) füllt Wort 20 Magiepunkte (eigene Regel nach dem Namen); Stärke-, Schutz- und Unverwundbarkeitstrank laufen Wort 21 Takte als Wirkung (`ItemsState::effects`, vermutet; was sie bewirken, setzt der Kampf um); die blaue Kugel (83) füllt beim Aufheben Wort 20 Magie (Handbuch S. 13). Animationen: `eat`, `drink`, beim Aufheben `duck` (gen_anim Platz 33; eine eigene Aufheben-Animation gibt es nicht, `docs/module-spieldaten.md`; vermutet).
- Ladung: magische Gegenstände (73 bis 80 und der Hammer 100) nach ihrem Satz in den Spieldaten (Abschnitt "Charge of the magic items"), Spezialangriffe in 30 s (`rules.h`, eigene Regel; ihre Sätze in den Spieldaten nennen 80 bis 400 s).

### Charge of the magic items

Word 16 of the `item_table` points to {float, float, flags}. On loading (`0x4cdf2e`) the first two become steps per tick, 1 / (6 * first) up and second / 100 down, and `0x4d2470` applies them every tick, except in cutscenes and dialogs (input system 2 or 4). Proven in the exe (GOG 1.23), tests `items_charge_by_record` and `items_charged_again`.

| Item | Full after (ticks) | Empty after (ticks worn) | Flags |
|---|---|---|---|
| 73 ice wand | 3900 | (shot) | `0x8080` |
| 74 fire sword, 75 lightning staff, 100 hammer | 4800 | (shot) | `0x8080` |
| 76 and 78 rings | 10800 | 2500 | `0x8080` |
| 77 ring of sight | 3600 | 5000 | `0x8080` |
| 79 golem scroll | 18000 | at once | `0x8480` |
| 80 LYCAN | 18000 | 2500 | `0x8480` |

- Flag `0x8000`: the item has a charge of its own. Flag `0x400`: usable only when full (`0x4f2070`); when it is full again the sound 0xb8 plays and its picture appears at the top right for 80 ticks.
- Only rings (type 12) and items with `0x400` drain while worn. An empty ring comes off (`0x512e90`), it can be put on again with any charge.
- Magic weapons lose charge only with a charged shot, see below.
- Own rule: the charge is kept in whole percent.

### Charged shots (items 73, 74, 75 and hammer 100)

Items of type 7 lie in the weapon hand, a ring can be worn beside them. Code `engine/game/combat_charged.cpp` and `combat_shots.cpp`, tests `magic_items_charged_shot`, `magic_items_empty_weapon_strikes`, `magic_items_interrupted_shot`.

Proven in the exe (GOG 1.23):

- A ranged attack (`0x499600`, `0x484f50`) takes the charge of one shot (`0x5111e0`): 25 percent, hammer 10. With less he strikes with the weapon.
- The hero plays slot 96 of the movement table (fcast). If he is interrupted before the shot leaves, the charge comes back (`0x47c3d0`).
- Kinds (`0x481400`), all with flag 31, so the damage formula of spells (WISDOM) applies:

| Weapon | Kind | Speed | Record in `damage.sct` | Element | Path |
|---|---|---|---|---|---|
| 73 ice wand, 100 hammer | 7 | 35 | 39 | 2 | straight |
| 74 fire sword | 8 | 25 | 65 | 1 | homing |
| 75 lightning staff | 9 | 30 | 66 | 8 | homing |

- Homing (`0x475b10`): 9 ticks straight, then each tick the direction turns by 0.07 of the way to the target. It ends for good once the target is dead, unseen (item 76) or behind the shot.

Own rules: the shot leaves at frame 12, word 2 of the slot (its meaning is assumed); the hero turns at once (the turning shots, slots 92 to 95, are not built); with an empty weapon and a bow the bow is used; looks and sounds are those of the orb of the element.

### Rings (items 76 and 78)

Code `engine/game/magic_items.cpp`, tests `magic_items_ring_unseen` and `magic_items_ring_against_spells`. Proven in the exe (`0x511870`), bits in object + 0x18:

- **76** (`0x40`): foes do not perceive the wearer. Putting it on makes everybody lose him as a target and ends his own attack (`0x487b50`); the search for targets (`0x468fd0`) and homing shots pass him over. He is drawn translucent (`0x48f780`), the player still sees him.
- **78** (`0x80`): spells and shots with flag 31 do him no damage (`0x48b590`), blows and arrows do.

Own rules: translucent means half and half and at once (the original fades from the feet up). Not built: voices 0x6e and 0x6f, the coloured flash of ring 78 and its glow. The bosses with an AI of their own still see the wearer of ring 76.

### Golem scroll (item 79)

Tests `magic_items_golem`, `magic_items_golem_levels`, `magic_items_in_savegame`. Proven in the exe (`0x50fca0`):

- The scroll is read, not worn, only with a full charge, and uses all of it. An earlier golem goes.
- `nsumgol` (type 213 of `chartemp.sct`) appears beside the hero in smoke. It fights the foes, they go for it, nothing hurts it (type bits `0x2400000`) and it does not parry.
- Its level is 6, 8 or 10 and it stays 50, 66 or 80 times 60 ticks (`magic_upgrade_data`, words 3 and 1), then it dies (`0x5133a0`). It also dies when no hero is on his feet.
- A second scroll raises the level of the first (`0x4f5960`), up to III.

Assumed: it stays behind when the party leaves the room. Not built: voice 3.

### Amulet LYCAN (item 80)

The only item of type 16, magic items slot 7. Proven in the exe (GOG 1.23), code `engine/game/werewolf.cpp`, tests `items_amulet_food_only` and `werewolf_*`:

- **Putting it on** (`0x50f570`) takes off everything else the hero wears and sets the flags `0x18000000`. While `0x10000000` is set he can only use food (`0x4f2070`), so he cannot take it off himself either. He eats without an animation, only with the sound 0x58 (`0x50f000`).
- **Change** (`0x50f570`, `0x50ebb0`): the hero plays slot 143 of the movement table (revbirth) in smoke (`0x4a4ee0`), sound 0xf3. When it ends he gets the figure from word 23 of the item (2621440, character 40, the werewolf) with its skeleton, movements and attacks (`0x5117a0`), and the wolf plays its slot 140 (tarasumn). Until then flag `0x8000000` is set and he obeys nobody. A hit that interrupts an animation leads straight to the end of the change.
- **Strength**: level + 2 with full life and magic (`0x48bea0`), favourite weapon class "bare hands", which gives the strong shares in the melee formula (`0x4967e0`).
- **End** (`0x513370`, `0x510380`, `0x511130`, `0x513d70`): once the charge is used up the wolf plays its slot 143 (werrbth) in smoke, sound 0xf8, then the hero has his figure, level and favourite weapon back and plays slot 140 (birth).

In the engine `Actor::set` stays the hero (items, portrait, base stats) and `Actor::look` is the wolf. The state lies in the stats fields of the figure, so saves need no new version.

Own rules:

- The former level comes back. The original takes two levels off and so loses one from level 15 on, because 16 is the limit.
- In cutscenes and dialogs the change happens without animations, and human animations from scripts are skipped for the wolf, they do not fit his skeleton.
- A hero who falls turns back first and the amulet comes off, the wolf has no animation for it.
- A script that equips something else ends the state (assumed). The worn amulet cannot be given away or put down in the inventory window.
- Numbers of the smoke (duration, rise, swirl) are from the exe, its picture is our choice.

## Gegenstände im Raum

- Am Boden: Modell aus Wort 8, gedreht mit `chars/items/itemspin.anm` (Wort 18, vermutet), sonst um die Hochachse. Handbuch S. 9: Mauszeiger über dem Gegenstand wird zur Hand, Klick schickt den gesteuerten Helden hin (MoveTo), im Takt hebt er auf, sobald er höchstens 110 Einheiten entfernt ist (eigene Wahl), der Gegenstand erscheint oben rechts. Klick woanders vergisst das Aufheben.
- Truhen: siehe unten.
- Beute: siehe unten.

## Beute der Gegner, blaue Kugeln

Gegner bekommen beim Anlegen die Gegenstände ihres Typs aus `chartemp.sct` (belegt: `0x451900` ruft `add_item_to_char` mit {Nummer, ausrüsten, Merker}), die Engine führt davon die mit Fallmerker; die Kampfausrüstung führt der Kampf. Stirbt eine Figur, fallen die Stücke mit Fallmerker sofort zu Boden (belegt: Tod `0x47e490` ruft `0x50ee10`). Blaue Kugeln (83 MAGICORB) tragen der Maim (zwei) und Gegner, denen das Raumskript sie gibt (haven/fountain, lmetalon/boar, palace/s_room_3); Aufheben füllt die Magie (Handbuch S. 13, Menge aus Wort 20 vermutet). Test `items_enemy_orbs`.

Dass eine Figur beim Entfernen (`remove_char`) ihre Beute liegen lässt, ist vermutet. Beim Raumwechsel verfallen die Gegenstände der Figuren; Händlerwaren legt das Skript beim Betreten neu an.

Offen: Schilde fallen im Original auch ohne Merker (`0x50ee10`, Art 3); das Original wirft nur, wenn der Held die Figur erreichen kann (`0x4fdcd0`); zwei Boss-Routinen legen eigene blaue Kugeln aus (`0x454590` "create_orb_in_direction", `0x45a320`).
- Vorsilbe i: `create_char("iapple", ...)` (davinner, glade; adesew04 icheese, chain ipie und idrumstik) legt keine Figur an, sondern einen Gegenstand am Boden (`ItemSink::spawn_ground_item`). Die Nummer ist der Eintrag der item_table, dessen Modellname (Wort 8) dem Namen ohne i entspricht; ohne Treffer (ilight in atro10) bleibt es eine Figur. Schon aufgehobene bleiben weg wie bei `put_item_in_position`. Belegt: Test `items_char_prefix_i_is_ground_item`, Bild im Spiel (Handzeiger über dem Apfel in davinner, Karte 3382).
- Gegenstände am Boden bleiben dem Raum (Ablegen, Beute); das Log nennt beim Betreten jeden mit Lage im Bild.

## Truhen

Figuren mit Vorsilbe b ("btreasure", silver-sct characters.md), denen das Skript Gegenstände gibt (adesew11: Schriftrolle 31, Gold). Klick: Hinlaufen, die Truhe klappt auf und wirft ihren Inhalt auf den Boden, dort hebt man ihn wie jeden Gegenstand auf.

Belegt an der Original-Exe (GOG 1.23):

- Zustand in `object_p + 20` (Wort 5), anfangs das vierte Argument von `create_char`: 14 zu, 15 offen (verdante/temple legt sie so an), 17 Mimik. Zustandstabelle bei `0x6ba95c`, Zeiger der Art 4 aufgelöst in `0x4cee50` (6 = `character_misc_p`, 7 = die Figur selbst).
- Öffnen `0x50d120`: Zustand 11, nach 14 Bildern 12 (`0x50d230`), dann fliegt ein Gegenstand nach dem anderen im Fächer vor die Truhe (Abstand zufällig 0 bis 15 Takte, Abwurf `0x512620`), wenn alle draußen sind 15. Die Skripte fragen danach: spires/entrance Skript 10 nimmt bei Zustand 11 den Steinschlüssel aus dem Rucksack, adesew11 startet dann einen Generator, Skript 9 in spires/entrance merkt sich Zustand 15.
- Verschlossen: `object_p + 24` Bit 12 (`0x1000`), Schlüssel in `character_misc_p` Wort 0. Der Klick (`0x48c580`) prüft, ob der Held den Schlüssel hat und kein Gegner im Raum ist; sonst Animation 100 ("no") und Ton 102, kein Hinlaufen. Der Mauszeiger über einer verschlossenen Truhe ist ein eigener (`0x497d10`). Das einzige Schloss in den Raumskripten, das so gesetzt wird: spires/entrance Zustand 1, Schlüssel 64 (den gibt Ganitos in deadgate/boneyrd3), Inhalt Amulett 80 und 50 Gold.
- `create_char` und `create_enemy` machen die neue Figur zum `script_object` (`0x48a70c`). Ohne das träfen `object_p + 24` und `character_misc_p` in spires/entrance eine fremde Figur.

Umsetzung (`ItemSystem::loot`, `request_loot`, `tick_chests`; Tests `items_locked_chest`, `items_chest_stays_closed_until_opened`):

- Eigene Wahl: Gegenstände ohne Flugbahn gleich am Ziel (220 Einheiten, aus Geschwindigkeit und Fall gerechnet), alle 8 Takte einer, Fächer in Schritten von 27 Grad um die Blickrichtung der Truhe. Ob die Blickrichtung der Engine die Vorderseite des Originals ist, ist offen (`docs/module-szene.md`).
- Eigene Wahl: über einer verschlossenen Truhe das Bild des Schlüssels wie an Türen.
- Animation: treasure.sct setzt Stehen = `flipopen` (50 Bilder) und Gehen = `opened`, beide ohne Schleifenkennzeichen (belegt an den Dateien). Eine Truhe hält darum Bild 0 (`AnimationSet::stand_loop`, Karte 3383), spielt beim Öffnen `flipopen` einmal und bleibt offen; eine offen angelegte zeigt `opened` (belegt `0x50d520`). Lerche, Hirsch, Lloyd und Baumgeist haben ebenfalls ein Stehen ohne Schleifenkennzeichen, laufen aber unverändert (Verhalten im Original offen). Test `items_stand_without_loop`.

Unsichtbare Truhen (Karte 3476). Belegt: `btreasure9` steht in 20 Räumen, das Skript ruft danach Funktion 170 (`0x48f690`). Sie setzt `object_p + 28` Bit 22 und einen besonderen Zeichenmodus an den Polygonen des Modells (`0x490150`). Mit Bit 22 ist die Truhe nicht anklickbar (`0x48c598`) und nicht zu öffnen (`0x50d168`). Sichtbar macht sie der Ring der Sicht: `0x512e90` ("maintain_equipped_ring", Wort 13 des Gegenstands = 56, das ist Gegenstand 77) startet an allen Objekten mit Bit 22 ein Einblenden, an dessen Ende `0x48ef50` das Bit löscht. Die Skripte finden die Truhe über ihre Figurnummer 0x170009 wieder: eine Ziffer am Ende der Kennung zählt zur Nummer (`0x4ca1e0`).

Umsetzung (Test `items_hidden_chest`): unsichtbare Truhen werden nicht gezeichnet und nicht angeboten, der angelegte Ring deckt sie sofort auf (ohne Einblenden). Offen: wie der Zeichenmodus des Originals aussieht (vielleicht ein schwaches Flimmern statt ganz unsichtbar); der Ring-Fall 56 deckt im Original auch unsichtbare Gegner auf, das ist hier nicht nachgebaut.

Raumwechsel (Karte 3476). Belegt: Figuren mit Vorsilbe b stehen in einer eigenen Liste (`0x48a4e0`); beim Verlassen schreibt `0x4cc4a0` jede mit Gebiet und Raum in die Figurengeschichte (`0x4cbe00`: Zustand, Merker, Lage, Inventar), beim Betreten entsteht sie wieder. Dass das vor dem Raumskript geschieht, folgt aus den Skripten (adesew11 fragt in Skript 0 nach der Truhe); den Aufrufer in der Exe habe ich nicht verfolgt. Umsetzung `game/char_history.*` (Spielstand Version 11): die Truhe behält ihre Kennung, damit Zustand, Schloss und Inhalt gelten bleiben. Tests `items_chest_survives_room_change`, `items_no_second_chest_on_revisit` (alle Räume mit Truhen). Eigene Regel: legt ein Skript seine Truhe bei jedem Betreten neu an (lmetalon/metleft, solange der Raum nicht geräumt ist), ersetzt die neue die gemerkte; im Original stünden vermutlich zwei deckungsgleich da. Wird der Raum beim Aufklappen verlassen, fliegt der Rest beim Zurückkommen heraus (eigene Wahl).

Ton beim Kopfschütteln: belegt `0x5100c0`, Funktion 162 mit Tonnummer 102 aus Satz 0, ohne Ort (Test `items_locked_chest`).

Offen:

- Der Filter beim Abwerfen (`0x50e750`: Waffen, von denen die Gruppe schon genug hat, verfallen, Bögen werden zu Köchern) ist nicht nachgebaut.

## Schlösser (`door_key.sct`)

Belegt (Test `items_tables`): `door_key_table_p` hat 20 Sätze zu 10 Wörtern {Gebiet, Raum, Ausgang, Gegenstand, x, y, z, 0, 0, Merker}; alle Gegenstände sind Schlüssel (56 bis 72) oder 99 (Zauberhorn); gno/screen3 Ausgang 1 braucht den Silberschlüssel 57, den der Hauswart in gno/boilintr gibt (`add_item_to_char(DAVID, 57, 0, 0)`, danach `fn_249`).

Belegt an der Original-Exe (GOG 1.23):

- Verschlossen ist ein Ausgang, dessen Türmerker (`scene_info_p + 12 + 4 * Ausgang`) Bit 0 tragen. Beim Start setzt `0x4fe430` das Bit an allen Türen aus `door_key.sct`; Funktion 113 (`0x500390`) schreibt dieselben Merker eines anderen Raums, und Raumskripte löschen das Bit selbst (gno/middle in Variante 1, rain/wiztower).
- Klick (`0x4aa560`): `CLICKED_DOOR` wird in jedem Fall gesetzt, auch an der verschlossenen Tür. Hat ein gewählter Held den Gegenstand (`0x512460`) und trägt der Satz Merker Bit 0, geht er nach x, y, z (`0x49c7e0`) und bekommt Befehl 6 (`0x4fe110`). Jeder neue Gehauftrag überschreibt den Befehl (`0x4b17d0`).
- Am Ziel (`0x480cd0` je Takt, dann `0x4aa340`): Merker Bit 0 weg, der Schlüssel wird aus dem Inventar genommen und gelöscht (`0x4f4d70`: `remove_item_from_char_pie`, dann Löschen), ein Leuchten an der Tür (`0x4fcb70`) und Ton 227.
- Der Raumwechsel setzt `CLICKED_DOOR` auf -1 (`0x4fe1d0`).

Umsetzung: `ItemSystem::lock_doors`, `exit_locked`, `unlock_point`, `unlock`; der Klick schickt den primären Helden ans Schloss (`Actor::pending_unlock`, im Spielstand ab Version 22), am Ende des Wegs geht die Tür auf. Durch die Tür führt erst der nächste Klick. Über der Tür zeigt der Zeiger das Bild des Gegenstands (Handbuch S. 9). Der verbrauchte Schlüssel fehlt in gno/screen3 nicht: das Raumskript fragt `create_item(57)` beim Betreten nur im Raumzustand 2 (Skript 14 und 11, "Door opened"), ist die Tür einmal offen, geht der Raum in Zustand 3 und fragt nicht mehr (Skript 2). Schlüssel 56 steht an beiden Seiten derselben Tür (gno/entrance Ausgang 2, gno/middle Ausgang 0); die zweite Seite öffnet gno/middle selbst (Skript 0 in Variante 1). Schlüssel 67 steht dreimal in der Tabelle, davon gibt es nur winter/palace25 Ausgang 1: winter/palace13 hat keinen Ausgang 4 und winter/palace30 fehlt in den Spieldaten. Eigene Regeln: es geht der primäre Held (die Exe nimmt den ersten gewählten mit Schlüssel); bricht der Weg ohne neuen Gehauftrag ab (Treffer), wird nicht aufgeschlossen (was die Exe dann tut, ist nicht geprüft); das Leuchten sieht aus wie der Türeffekt der Skripte (vermutet). `open_all_doors` (havenadd) öffnet keine Schlösser: die Exe liest es nur in der Bildschleife (`0x505760`) und lässt dann die Prüfung `0x4ab1e0` aus, die nach dem letzten Gegner die Türen freigibt; der Klick (`0x4aa560`) fragt es nicht, und jeder Raumwechsel setzt es auf 0 (`0x4fe1d0`). Bis 07.12.2026 hielt die Engine nach havenadd jedes Schloss für offen. Test `items_key_opens_exit`: ohne Schlüssel kein Raumwechsel; mit Schlüssel erst zu, am Schloss offen und der Schlüssel weg, der nächste Klick führt nach gno/screen7; ein anderer Gehbefehl bricht ab; ein Spielstand auf dem Weg läuft weiter. Spielstände aus der Zeit vor den Türmerkern (bis 06.12.2026) haben die Bits nicht, dort stehen noch nicht aufgeschlossene Türen offen.

## Story-Gegenstände an Türen und im Hintergrund

Handbuch S. 9: "Story objects can be used in several ways. By talking to characters, clicking on doorway icons, or clicking on items in the background." Es gibt dafür keine eigene Handlung in der Engine: der Klick setzt `CLICKED_DOOR` bzw. `global_zone_type` (`docs/module-handlung.md`, Klickflächen), das Raumskript fragt `create_item` und nimmt den Gegenstand mit 181. Beispiele aus den Skripten (Test `items_story_at_doors_and_scenery`):

- rain/wiztower Zustand 2, Ausgang 0: verschlossen, `door_key.sct` nennt das Zauberhorn 99 mit Merker 0. Skript 7 führt den Helden vor die Tür, prüft mit Funktion 299, ob er jenseits der Linie steht, bläst das Horn, nimmt es und löscht Bit 0.
- rain/adesew02 Zustand 2, Klickfläche 18: mit dem Ventil 98 dreht der Held das Wasser ab, die Szene wartet auf Bild 149 der Raumanimation und führt nach palace/s_throne.
- lmetalon/black_in und bloodfal: Analect 84 an der Klickfläche 18 (nicht im Test).

Dafür nötig waren, jeweils an der Exe belegt:

- `control_char_p` zeigt auf den gesteuerten Helden (rund 200 Fundstellen; vorher immer 0).
- Funktion 299 prüft, ob eine Figur jenseits einer Linie steht: Vorzeichen von (B - A) x (Figur - A) in der Draufsicht (`0x495290`), kein Quader wie in `docs/funktionen.tsv` vermutet.
- Wort 1 des Steuersatzes einer Raumanimation ist das laufende Bild (`0x506f10`).

Offen: der Held nimmt den Gegenstand nicht sichtbar in die Hand (Funktionen 85, 306).

## Türregel (Ausgänge im Kampf zu)

Belegt an der GOG-Exe 1.23, gebaut in `engine/game/doors.cpp`, Tests `game_doors_closed_in_fight`, `game_doors_unreachable_foe`, `game_doors_open_after_unreachable_foe_died`, `game_doors_atro_queen`.

- Jeder der 8 Ausgänge hat ein Merkerwort `scene_info_p + 12 + 4 * Ausgang`, Anfangswert aus `levels.sct`. Bit 1 verschlossen, 2 führt, 4 tot, 16 die Engine setzt 2 nicht.
- Klick: `CLICKED_DOOR` wird immer gesetzt (`0x4989de`), dann `0x4aa560`: bei 4 geschieht nichts. Mit 1 und 2 schließt der Klick mit dem Schlüssel auf. Durch die Tür geht es nur mit 2 und ohne 1.
- Merker 2 setzt die Exe selbst an allen Ausgängen ohne 16 (`0x4aa4b0`), sobald kein vom ersten Helden erreichbarer Gegner mehr im Raum ist. Geprüft wird jedes 32. Bild, je Durchgang ein Gegner reihum (`0x4ab1e0(0)` aus der Bildschleife `0x505760`, Erreichbarkeit `0x4fdc50`).
- Eigene Regel (Karte 4093): ist die Gegnerliste leer, setzt die Engine die Zahl der unerreichbaren Gegner auf 0. Die Exe lässt sie stehen (`0x4ab2ab`): starb der letzte Gegner, nachdem ein unerreichbarer gezählt war, vergleicht sie 0 für immer mit der alten Zahl, und der Raum bleibt zu (gefunden in chains/room2, Durchspiel-Lauf mit Startwert 12).
- Gelöscht wird Merker 2 beim Raumwechsel (`0x4fec80`), beim Anlegen eines Gegners (`0x48a4e0`) und wenn `set_char_type` eine Figur zum Gegner macht (`0x49c220`).
- `open_all_doors` (`0x7f6d30`) hält die Prüfung an. Es heißt nur so: jeder Raumwechsel setzt es auf 0 zurück (`0x4fe1d0`).
- Nicht nachgebaut: die Exe zählt Gegner in Sonderzuständen immer als erreichbar (Typbit `0x40000` und zwei Felder, gesetzt von einzelnen Endgegner-Auftritten wie `0x4534e1`), und `0x50d640` (Aufrufer `0x50d10f`) macht eine Figur zum Gegner; was dort geschieht, ist nicht geklärt. `0x4ab9c0` verlangt vor dem Durchgang zusätzlich `0x497c90` je Held, nicht untersucht.

## Gold, Munition

Belegt (`ammo_list_p` in weapons.sct, Test): Paare {Name, {Höchstwert, a, Menge je Fund, b}}: Money 1000000, Arrows 105 (15), Knives 50 (10), Axes 40 (10), Bombs 30 (5), Fire 100 (10). Umgesetzt (vermutet): Gold höchstens 1000000; ein Köcher gibt Wort 20 Pfeile (15), Wurfwaffen die Menge je Fund; Schleuder und Bögen zeigen die Pfeile als Ring im Kreismenü (Handbuch S. 11). `consume_ammo` für den Kampf.

`universal_inventory_p` (weapons.sct) ist eine Liste von Paaren {Gegenstand, 32} über fast alle Gegenstände; vermutet eine Prüf- oder Schummelausstattung, nicht genutzt.

## Händler

Waren eines Händlers sind die Gegenstände, die das Raumskript der Figur gibt (belegt: exbarrac gibt NVILOWFAT Apfel, Gemüse, Brot, Käse, später Keule, Pastete, Kuchen, Ratte, alle mit `a` = 0). Preis = Wort 3 der `item_table` (vermutet): Nahrung 5 bis 50, und jede Nahrung heilt (Wort 20) genau das Vierfache ihres Preises außer der Ratte (30 und 130); Tränke 50 bis 200, Schlüssel 800, Ringe 380, Schriftrollen und Schilde 1000, Story-Gegenstände 10000 (nicht zu kaufen). Kaufen zieht das Gold ab, gibt den Gegenstand dem gesteuerten Helden und erhöht die Spielvariable `items_bought` (exbarrac und h_orout fragen danach). Der Händler behält seine Waren (eigene Wahl, Handbuch S. 16 "Traders often bring new goods").

Eine `$`-Antwort (`DialogPhase::Trade`) öffnet das Handelsfenster (`game::DialogTrade`, `engine/game/dialog_trade.*`, Test `items_dialog_trade`): `ItemSystem::trade_request(session, händler)` liefert `TradeRequest` (Händler, Angebote mit Preis, Menge, Zahl in der Gruppe, Gold). Händler ist der Gesprächspartner, sonst (Skriptdialog, oder er hat nichts) die nächste Figur mit Waren in 600 Einheiten (`trader_near`). Schließt das Fenster (Haken, Kreuz, Esc) oder hat niemand Waren, schickt es einmal `DialogClose`; geht der Dialog ohne das Fenster weiter (Autopilot), wird der Korb verworfen. Esc beendet solange weder `-game` noch das Spielmenü. Im Koop handelt nur der Gastgeber (eigene Wahl). Belegt am Lauf in verdante/exbarrac: NVILOWFAT, Apfel und Käse gekauft, 500 auf 475 Gold, Kreuz und Esc ohne Kauf (Karte SIL-7796). Handbuch S. 16: Preis über dem Gegenstand, unten rechts die Zahl im Besitz, Linksklick legt in den Korb (Gold wird angezeigt abgezogen), rechte Taste nimmt zurück, Haken kauft, Kreuz geht ohne Kauf. Lage und Aussehen des Fensters sind eigene Wahl. Korb und Kaufregeln liegen in `game::TradeCart` (`engine/game/trade_cart.*`, Test `items_trade_cart`), das Fenster macht nur Eingabe und Darstellung.

## Spielstand

`ItemsState::write(out)` und `ItemsState::read(ByteView)` (Kennung "ITEM", eigene Fassung 1, little-endian, wirft bei falscher Kennung, Fassung oder zu kurzen Daten); `ItemSystem::state()`/`set_state()` holen und setzen ihn. Gedacht als eigener Abschnitt im Spielstand (`SaveAccess` auf master); `SaveGame::items` (Liste `SaveItem` mit Besitzer, Art, Anzahl, Ladung, Merker) reicht nicht für Gegenstände am Boden, Schlösser, Munition und Fundorte, darum die eigene Binärform. Versionsnummern des Spielstands ändert dieser Zweig nicht. Test `items_state_roundtrip`: schreiben, lesen, gleich, in ein frisches System geladen ist das Schwert in der Hand und die Tür offen; abgeschnittene Daten werfen.

## Oberfläche (`app/game_items_ui`)

- Kreismenü: rechte Taste (ohne Strg, nicht über einem Porträt) öffnet (Handbuch S. 10). Im modernen Schema öffnet stattdessen die Taste `KeyAction::RingMenu` (Vorgabe R, ini `key_ring_menu`) an der Mauslage, die rechte Taste bleibt in der Welt frei (eigene Regel, `GameItemsUi::set_modern`); im offenen Kreismenü, im Inventar und im Handel behält sie in beiden Schemata ihre Aufgaben. Untermenüs nach `fill_item_view`: je Art ein Feld mit der Zahl in der Gruppe, grüner Edelstein, wenn der gezeigte Held sie trägt, Ring als Ladung, Schildstärke oder Munition, Stufe der Kugel. Benutzen siehe oben; Tab und Klick auf die Mitte wechseln den Helden. Rucksack > Inventar öffnet das Inventarfenster.
- Inventar (`ui::InventoryWindow`): zehn Spalten, Werte, Gold und Pfeile wie im Original (`docs/module-oberflaeche.md`), die Welt steht, die Leiste ist weg. Klick benutzt, Ziehen gibt ab oder legt ab (eigene Regeln).
- Schaden einer Nahkampfwaffe in der Infozeile (belegt, statisch an `0x496410`): die Rechnung des Hiebs (`0x4967e0`, `docs/module-kampf.md`) mit der größten der Schadenszahlen 0, 1 und 3 (Zahl 2 sieht die Exe nicht an), mit Stufengrenze und Lieblingswaffe des gezeigten Helden, ohne Würfel, kritischen Treffer und Schwäche eines Opfers, gerundet. `rules::shown_damage` und `rules::melee_damage` teilen sich dafür `weapon_swing`. Davids Kurzschwert auf Stufe 1: 6. Der gewürfelte Treffer liegt bei 80 bis 120 % davon.
- HUD: dritter Balken = Stärke des ausgerüsteten Schilds, oben rechts der zuletzt aufgehobene Gegenstand (100 Takte), Kugel am Porträt.
- Modelle in der Hand: Knoten aus Wort 6 der Gegenstandstabelle (19 Waffen, 23 Bögen und Schilde; belegt: `0x5119e0`). Erhebung über die sechs Heldenmodelle (cagen, chiaro, david, jug, sekune, vivienne): alle haben 46 Knoten gleichen Aufbaus, 16 bis 19 und 20 bis 23 sind die beiden Arme mit Hand am Ende, 39 und 41 netzlose Knoten an denselben Stellen wie 23 und 19. Im Bild ist 19 die rechte, 23 die linke Hand (`docs/module-szene.md`). Kugeln werden nicht gezeichnet (nur `fire.chr` hat ein Modell). Ausgerüstete Gegenstände anderer Figuren (Gegner) hängen genauso.
- Schalter für Prüfläufe: `-item n`, `-equip n`, `-gold n`, `-drop n` (Gegenstand n liegt 250 Einheiten neben David).

## Bildbelege

Im Bilderordner der Karte (BMP und PNG), Entwicklungsrechner, 640 x 480, mit `-input` erzeugt, Raum gno/boilarea:

| Datei | Inhalt |
|---|---|
| `items-kreismenue` | Kreismenü auf rechte Taste: acht Untermenüs, David mit 96 Leben und 37 Magie, Rucksack hervorgehoben |
| `items-kreismenue-waffen`, `items-kreismenue-breitschwert` | Handwaffen: Kurzschwert mit grünem Edelstein; Klick auf das Breitschwert rüstet es aus, der Edelstein wechselt |
| `items-kreismenue-rucksack` | Rucksack: Inventar, Tränke, Schlüssel, fünf Story-Plätze |
| `items-rucksack` | Inventarfenster mit echten Gegenständen (Feuerkugel, Kurzbogen, Kurz- und Breitschwert, Heil- und Magietrank, 2 Äpfel, Brot, Holzschild, Silberschlüssel, Goldring), Werte aus david.sct, Gold 120 |
| `items-schwert-hand`, `items-schwert-hand-nah` | David mit Kurzschwert in der Hand, daneben der Silberschlüssel am Boden |
| `items-breitschwert-hand`, `items-breitschwert-hand-nah` | nach dem Wechsel im Kreismenü das Breitschwert in der Hand (Sekune dahinter) |
| `items-boden-schluessel`, `items-aufheben`, `items-aufgehoben` | Handzeiger über dem Schlüssel am Boden, Klick, David geht hin, Schlüssel weg und oben rechts angezeigt |

## Belegt, vermutet, offen

Belegt (Test oder Daten): 20 Schlösser mit Schlüsseln aus der Tabelle; Munitionstabelle; Goldmenge im hohen Halbwort der Mengenargumente; `create_item` sucht statt anzulegen (adesew02); alle 105 Gegenstandsnummern aus Skripten und Gegnereinträgen haben einen Eintrag, alle 93 genannten Modelle gibt es; gleicher Knotenaufbau der Heldenmodelle; Schlüssel öffnet gno/screen3 Ausgang 1 und führt nach gno/screen7; Zustand schreiben/lesen gleich.

Vermutet: Bedeutung der Funktionen 96, 175, 182, 202, 247, 249; Preise aus Wort 3; Aufheben-Animation `duck`; Trankwirkungen und Dauer; Beute beim Entfernen einer Figur; Gruppenrucksack bei `get_char_item_if_exists`.

Eigene Regel: Anfangsausrüstung Davids; Stapeln; Reichweite beim Aufheben; Fundorte bleiben leer; Händler mit unbegrenzten Waren; Lage des Handelsfensters.

Offen: `universal_inventory_p`; mehrere Helden mit demselben Spezialangriff (Handbuch S. 12, hier ein Stück je Held); ob das Spiel bei offenem Kreismenü anhält (hier läuft es weiter); Gegnerausrüstung aus chartemp beim Anlegen (Aufgabe des Kampfs: `give_actor` steht bereit).
