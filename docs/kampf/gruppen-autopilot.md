# Kampf: Spezialangriffe, Laufgruppen, Generatoren, Autopilot

Ausgelagert aus `docs/module-kampf.md`.

## Spezialangriffe, Munition und automatisches Feuern (Karte 3294)

- Spezialangriff (Handbuch S. 5 und 8): Taste `L` oder Strg plus Linksklick halten löst `Command::Action::Special` aus. `ItemSink::special_code` liefert den Angriffssatz des ausgerüsteten, voll geladenen Spezialgegenstands (24 bis 31, Bit 8 bis 15 in Wort 4 gibt die Nummer n, Code 0x30014 + n). Belegt über die Namen der Sätze in den Figurenskripten: 0x100 Netz des Todes gleich `flash`, 0x200 Sensenmann `fatal`, 0x400 Hackbeil `cutter`, 0x800 Sense `dethspin`, 0x1000 Falke `tumble`, 0x2000 Berserker `laters`, 0x4000 Hurrikan `2hurrica`, 0x8000 Armageddon `armaged`. Beim Start des Angriffs entlädt `special_fired` den Gegenstand (Ladung 0), er lädt sich wie bisher wieder auf. Test `items_special_attack`.
- Munition: ein Fernkampfschuss eines Helden kostet ein Stück der Gruppenmunition (`ItemSink::consume_shot`): Kurz- und Langbogen Pfeile, Feuerbogen Feuer, Messer, Äxte und Bomben je ihre Art, Schleuder und Glaive unbegrenzt (Zuordnung nach den Namen, vermutet). Ist sie leer, fällt der Schuss aus und der Held rüstet die nächste Fernwaffe mit Munition aus (Handbuch S. 5 "Auto Change Weapons"). Gegner schießen ohne Munition. Test `items_ranged_ammo`.
- F5 bis F8 (Handbuch S. 7): `Command::SetShots` setzt für die gewählten Helden 1, 3, 5 oder unbegrenzte Schüsse (`Fighter::auto_shots`). Ein Gefährte, den der Spieler nicht führt, feuert nur noch so viele Schüsse selbst und kämpft danach im Nahkampf; Vorgabe unbegrenzt (bisheriges Verhalten). Die Schüsse zählen nur beim automatischen Feuern der Gefährten, nicht beim Schuss des Spielers. Offen: Zauber zählen noch nicht mit (die Magie feuert nicht automatisch), die Zahl oben links an der Waffe im Inventar (Handbuch S. 7) fehlt. Test `items_auto_shots_keys`.
- Mehrere Helden mit demselben Spezialangriff (Handbuch S. 8): ein Stück je Held bleibt eigene Regel.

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

Beute (Befehl 10, Karte 4093), belegt an der Exe: eine Liste von Gegenstandsnummern bis -1, auf 83 (blaue Kugel) und 85 (Gold) folgt ein Zusatzwort. Beim Start mischt `0x4c6810` die Liste und lost für jeden Gegenstand einen anderen Gegner aller Wellen aus (Maske mit 32 Bit, Nummer = Welle * Gegner je Welle + Rest - 1). Beim Erzeugen (`0x4c6f70` durch eine Tür, `0x4c7090` an einer Lage) bekommt der Gegner sein Stück mit `add_item_to_char(Gegner, Nummer, 1, 0)`, es fällt also bei seinem Tod. Das Zusatzwort liest die Exe ein und benutzt es nie, Gold überspringt sie bei der Übergabe (`0x4c7100`). Wanderer geben keine Beute (`0x4c85d0` übergibt immer -1).

Gezählt über alle Raumskripte (GOG 1.23 deutsch, 343 Generatoren): 130 haben Beute, keiner Gold. Es ist fast nur Nahrung (Apfel 46-mal, tote Maus 30, Brot 27, Käse 26, Gemüse 19, Pastete 12, Keule 9), dazu blaue Kugeln (9), Wurfmesser (5), Wurfäxte (5), Feuerköcher (5) und zwei Tränke (34, 38). Eigene Grenze: mehr Gegenstände als Gegner werden gekürzt, die Exe suchte dort endlos. Tests `items_generator_loot` (rain/btmstair), `generators_savegame_loot` (Spielstand Version 23).

Nicht umgesetzt oder offen: Unterdrücken der KI (11), Gruppennummer (6), Meiden der Eingangstür, Befehlslisten der Wanderer (15, 16; Befehl 16 im Modus 1 hinge im Original vermutlich), Befehle 13 und 19. Spielstand Version 8 speichert die Generatoren; ein Raumwechsel verwirft sie. Tests `generators_enemy_waves` (rain/adesew02), `generators_wandering` (haven/pathend), `generators_savegame_roundtrip`.

## Der Autopilot im Kampf (Karte #3823)

Der Autopilot (`Autopilot::dodge_swing` in `engine/game/autopilot.cpp`, Routenfahrer und Kampf-Bot des Durchspiel-Laufs, `docs/durchspielen.md`) kämpft nicht mehr nur mit dem Schlag auf den nächsten Gegner, sondern wie ein Spieler, der den Schwung sieht. Er benutzt nur Spielerbefehle (Schlag, Ausweichen).

- Holt ein Gegner im Umkreis von 350 Einheiten aus (`Phase::Attack`, Treffer noch nicht gewertet), schlägt der Held nicht zu: ein Hieb legt ihn für seine ganze Animation fest (`attack_at` nimmt in der Zeit keinen Befehl an), der Treffer träfe ihn. Vier Takte vor dem Treffer des Gegners (`phase_start + hit_frame`) gibt er den Befehl "Ausweichen". Gemessen am Lauf (je Startwert bis `06_keller`, Keller von Gno): Vorlauf 2 Takte 14 von 16 grün, 3 Takte 14 von 16, 4 Takte 32 von 32 (Startwerte 1 bis 32), 5 Takte 15 von 16, 7 Takte 4 von 8; ohne die Taktik 6 von 8 (Startwerte 1 bis 8).
- Das Ausweichen schützt nur vor Hieben. Dass es den ganzen Schaden der Animation verhindert, ist eine eigene Regel der Engine (`apply_hit`, Handbuch S. 7 sagt nur "Ausweichen"). Zauber und Feuerbälle (Dämon in gno/screen6) gehen durch `take_damage` und kennen kein Ausweichen, der Schild fängt sie nicht.
- Damit der Held nicht ewig nur ausweicht (zwei Imps holen abwechselnd aus, Fledermäuse im Takt der Ausweichanimation), schlägt er nach 80 Takten Abwehr am Stück 90 Takte lang zu.
- `attack` on a target that has not lost life for 600 ticks: the hero strikes the nearest foe within 200 units first, however strong it is (`Playthrough::harasser`, card #5611). Proven with the Russian data, seed 5, haven/pathend: David dodged the golem's blow, swung, and in that moment the earth spell of the plague man (20 life, 144 units away) broke the swing off, every 80 ticks for 5800 ticks without a single hit. The target never changed, so no distant foe was involved. Now the plague man falls first and the golem 28 ticks later. Test `playthrough_attack_stalled`.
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
