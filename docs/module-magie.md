# Modul Magie: Kugeln, Zauber, Effekte

Stand 02.12.2026, GOG-Fassung 1.23 deutsch (Build 22789). Code: `engine/game/magic*`, `engine/game/damage.h`, `engine/scene/effects_*`, Darstellung im Spiel `app/magic_view.h/.cpp`, Test `tests/test_magic.cpp` (Filter `magic_`).

"Belegt" heißt: an den Spieldaten geprüft und im Test festgehalten oder am Bild eindeutig. "Vermutet" heißt: Deutung ohne Gegenprobe am Original. "Eigene Regel" heißt: das Original ist nicht belegbar, die Engine legt fest (Stellschrauben oben in `engine/game/magic.h`). "Offen" heißt: gelesen, Bedeutung unbekannt.

## Quellen

- Spieldaten: `chars/fxscrdef.sct` (Effektskripte), `sprites/alphamap.sct` (Alpha-Tabellen), `sprites/sprites.sct` (Liste der Spriteblätter), Effektblätter `sprites/direct.spr`, `xplode.spr`, `twinkle.spr`, `equipfx.spr`, `alphaspr.spr`, `star.spr`, `glass.spr`, `*orb.spr`, Geschossmodelle `chars/items/<name>.chr` aus `chars/extra.sct`, `sound/sfxdefs.sct`, Zauberwerte über `engine/gamedata` (`docs/module-spieldaten.md`, Abschnitt Zauber).
- Handbuch der GOG-Fassung (`manual.pdf`): S. 11 (Kugeln im Kreismenü, eine Kugel je Held, beidhändig), S. 13 (acht Kugeln, drei Stufen, F1 bis F3, Fern- und Flächenzauber mit Strg, rote und grüne Hand, Magie erholt sich langsam, blaue Kugeln der Gegner), S. 14 (Tasten: Magic Level 1 bis 3, "Select Last Magic" 8), S. 16 ("Not all orbs are offensive. Try casting some on your other heroes.").
- silver-reversing-sct (ohne Lizenz, nur gelesen, nichts ausgeführt): `docs/catalog/3d_fx.md` (Namen der 3D-Effekte), `functions.md` und `func_refs/64.md`, `232.md`, `244.md`, `246.md`, `286.md` (Fundstellen), `gamevars.md` (Namen `area_*_fx_scripts`, `char_gen_fx_scripts`, `misc_fx_scripts`, `alpha_map_data`), `out/fxscrdef.tsct`, `out/alphamap.tsct`, `out/sprites.tsct`, `out/sfxdefs.tsct`, `out/aftsroad.tsct`, `out/boilarea.tsct` zum Verständnis. Die Engine liest alle Tabellen selbst aus den Spieldateien.

## Aufbau

| Datei | Inhalt |
|---|---|
| `engine/game/magic.h/.cpp` | `MagicSystem`: Kugeln der Gruppe, ausgerüstete Kugel und Stufe je Held, Zaubern (Kosten, Abklingzeit, Zauberanimation), Geschosse, Flächenzauber, Wirkung (Schaden, Heilung, Verlangsamung, Licht), Gegner mit Kugel, Effekte der Raumskripte, Töne |
| `engine/game/magic_fx.h/.cpp` | Effektskripte aus `fxscrdef.sct` lesen und abspielen (Licht- und Ausblendstufe, Töne) |
| `engine/game/magic_api.cpp` | Skriptfunktionen 64, 232, 244, 246, 286 als Methoden von `GameApiImpl` |
| `engine/game/magic_input.h/.cpp` | `MagicInput`: Bedienung klassisch (Strg plus Klick, F1 bis F3, 8) und modern (Strg plus 1 bis 8, Q, G) |
| `engine/game/damage.h/.cpp` | `apply_damage`, `apply_heal`, `is_defeated`: schmale Schnittstelle für Magie und Kampf, geht an `CombatSystem::take_damage`/`heal` |
| `engine/scene/effects_sprite.h/.cpp` | Effektblätter laden, Alpha-Tabellen, Billboards mit Raumkamera und Verdeckung, Striche, Lichtstufe |
| `engine/scene/effects_particles.h/.cpp` | Teilchen ohne Zustand für RAIN, SNOW, DRIP, SJET, FIRE, FHOLE, SPARK, ROCKFALL, WISP und eigene (AREA, DOOR, TELE, HEAL) |
| `app/magic_view.h/.cpp` | liest `MagicSystem` und zeichnet in die Raumszene des Spiels |

Haken in gemeinsamen Dateien (klein, abgegrenzt):

- `engine/game/command.h`: `Command::Kind::SelectOrb` und `CastSpell`, Felder `orb`, `level`, `area`, `Command::select_orb`, `Command::cast`.
- `engine/game/game_session.h/.cpp`: `Actor::time_scale` (Zeitzauber, wirkt in `speed()` und im Bildvorschub), `actor_mut()`, `magic()`, `friend class MagicSystem`; Aufrufe `magic_->reset()` (Ende von `reset_state`), `leave_room()` (Raumwechsel), `apply()` (zwei Befehle), `tick()` (nach den Figuren), `state_hash()`.
- `engine/game/game_api_impl.h`: fünf Deklarationen, Umsetzung in `magic_api.cpp`.
- `engine/game/sinks.h`: `AudioSink::play_file` (Ton nach Dateiname, Grundfassung leer).
- `app/game_view.cpp`: `MagicView` im Zeichner, `MagicInput` vor `ClassicInput`, Mauszeiger, `DeviceAudio::play_file`, Optionen und Eingabeskript (unten).

## Schnittstelle

```cpp
#include "game/magic.h"
MagicSystem& m = session.magic();
m.give_orb(0);                                   // Gruppe besitzt die Feuerkugel (später Baustein Gegenstände)
m.equip(hero_handle, 0);                         // oder Command::select_orb(0, stufe) über submit
session.submit(Command::cast(false, ziel));      // Fernzauber auf eine Figur, Command::cast(true) Fläche
m.cast(caster, area, ziel, punkt);               // sofort, ohne Befehl (Gegner, Tests)
m.effects(), m.projectiles(), m.light_factor(), m.fade_level(figur);  // für die Darstellung

#include "game/damage.h"                         // für Kampf und Magie
DamageInfo d; d.source = angreifer; d.amount = 12; d.element = 1; d.kind = DamageKind::Melee;
DamageResult r = apply_damage(session, ziel, d); // r.dealt, r.killed
apply_heal(session, ziel, 30);
```

Schaden: der Aufrufer rechnet mit `engine/gamedata/rules.h` (Zauber: `rules::shot_damage` bzw. `rules::area_damage`, ohne Rüstung), `apply_damage` bucht nur. Seit der Zusammenführung mit dem Kampf (02.12.2026) gibt es einen Weg für Leben und Tod (`docs/module-kampf.md`, Abschnitt "Schaden und Heilung"): `apply_damage` und `apply_heal` gehen an `CombatSystem`, ein Zaubertreffer zählt wie ein Hieb (Merker "getroffen", Trefferzähler, der Getroffene wird aufmerksam und nimmt den Zaubernden als Ziel, Trefferanimation), bei 0 stirbt die Figur über `CombatSystem::kill` (Gegner: Todesanimation Platz 38, Liegezeit, Raum verlassen; Helden: nächster Held primär, alle tot: Game Over im Spielablauf). `MagicSystem::note_defeat` merkt dann nur das Ereignis `Defeat`; die eigene Todesanimation der Magie (3 s liegen, dann den Raum verlassen) gilt nur noch mit einem fremden `CombatSink`. Lebenspunkte stehen in `Actor::hp`/`hp_max`, Mana allein bei der Magie (`Actor::mp`/`mp_max`, Erholung hier, nicht im Kampf).

## Kugeln und Zauber

Zahlen belegt über `engine/gamedata` (Test `magic_cost`): Kosten Fernzauber Feuer, Eis, Blitz, Erde, Säure 6/30/100, Fläche 18/60/200, Leben 40/120/200, Zeit 15/40/125 und 30/80/150, Licht 100 und 250. Schaden wie die Exe (`docs/module-kampf.md`, "Schaden von Geschossen und Zaubern") mit den laufenden Werten des Zaubernden. Fernzauber, Satz je Kugel und Stufe belegt (`0x47c750`): Feuer 0 bis 2, Eis 3 bis 5, Blitz 6 bis 8, Erde 9 bis 11, Säure 12 bis 14, Licht immer 15. Eis und Säure Stufe 2 sind eine Salve aus 15 Geschossen im Abstand von 2 Takten (`0x47ba60`, `0x480a90`); der Fächer aus drei Geschossen bei Säure Stufe 3 fehlt. Fläche: vermutet die Sätze des Elements ab 16 mit Grundschaden in Wort 2, einmal je Ziel.

| Regel | Festlegung | Stand |
|---|---|---|
| eine Kugel je Held, jede Kugel nur einmal | `equip` nimmt sie dem anderen Helden ab | Handbuch S. 11 |
| Stufe | `rules::orb_level(Einsätze)`: Stufe 2 nach 20, 3 nach 60 Einsätzen; F1 bis F3 wählen höchstens die erreichte | Handbuch S. 13, Zahlen eigene Regel (rules.h) |
| Kosten | beim Zaubern abgezogen; reicht die Magie nicht, kein Zauber ("Fizzle") | Zahlen vermutet (spieldaten), Ablauf eigene Regel |
| Erholung | `rules::magic_regen`: 0,5 + 0,02 x WISDOM je Sekunde (David 1,0; Test: 5 Punkte in 5 s) | eigene Regel (rules.h) |
| Ablauf | Zauberanimation Platz 96 "fcast" bzw. 131 "areablst", Geschoss verlässt die Hand nach 8 Takten, nächster Zauber frühestens nach 14 Takten | Animationsnamen vermutet, Takte eigene Regel |
| Geschoss | 32 Einheiten je Takt (960/s bei 30 Takten) aus 150 Einheiten Höhe, folgt dem Ziel (Brust 120 über dem Fuß), Treffer unter 70 Einheiten, verpufft nach 120 Takten; Blitz ist ein Strahl, der im nächsten Takt trifft | eigene Regel; die Exe führt Zauber als Geschosse derselben Tabelle wie Pfeile (`docs/module-kampf.md`, "Geschosse") und lenkt sie mit `0x475b10` nach |
| Zielflächen | eine Fläche der Art 18 bis 25 zählt nur von vorn, wenn sie auf dem Flugstück die erste ist | belegt (`0x492930`) |
| Wände | Zauber fliegen durch, die Exe endet an der ersten Fläche | offen: die Bahn der Exe ist nicht nachgebaut, mit dieser Bahn fand eine Stichprobe in spires/steproom keinen Boden mit freier Sicht auf die Fischmänner |
| Geschossmodell | `extra.sct` über `SpellInfo::projectiles`, eines je Stufe: Eis iceshard, icomet, wandbolt; Erde erock1 bis 3; Säure acidbolt; Licht lightorb, Datei `chars/items/<name>.chr` (alle 9 lesbar, Test) | Zuordnung je Stufe vermutet |
| Flächenzauber | trifft im Halbmesser um den Zaubernden alle Gegner (zaubert ein Gegner: die Helden); Halbmesser = Wort 6 des Flächeneintrags in `damage.sct`, wenn 100 bis 1.500: Feuer 650, Eis 650, Säure 250, Licht 100; sonst 400 | Wort 6 als Halbmesser vermutet (spieldaten: "sehen nach Radien aus"), Rest eigene Regel |
| Leben | heilt 30/80/160 Punkte; Fernzauber auf ein Ziel, ohne Ziel auf sich; Fläche heilt die Gruppe im Halbmesser | Handbuch S. 16 (wirkt auf eigene Helden), Zahlen eigene Regel; `damage.sct` hat für Leben keinen Eintrag (belegt) |
| Zeit | Ziel bzw. alle Gegner im Halbmesser laufen mit 50/40/25 % Tempo für 5/8/12 s (`Actor::time_scale`) | eigene Regel nach den Tönen "slow", "fast"; kein Schadenseintrag (belegt) |
| Licht | Lichtball bzw. Lichtfläche mit Effektskript `area_light_fx_scripts` 0 (Raum hellt auf), Schaden nach `damage.sct` | Fernzauber-Satz 15 und Rechnung belegt, Flächensatz 30 vermutet, Lichtstufe siehe unten |
| Gegner | 21 Gegnertypen in `chartemp.sct` tragen eine Kugel (fire_sprite, grow_snow_sprite, snow_sprite, plagueman_earth, plagueman_time, ratgod, fire_fishman, drop_fire_fishman, beholder_red, beholder_purple, flayer, drop_flayer, earth_flayer, acid_flayer, lightning_flayer, drop_earth_flayer, drop_acid_flayer, drop_lightning_flayer, swamp_tarra, battle_fuge, dead_queen; belegt, Test). Sie wirken alle 4 s einen Fernzauber der Stufe 1 auf den nächsten Helden in 900 Einheiten, ohne Magiekosten | Kugeln belegt, Verhalten eigene Regel (KI-Wörter offen) |

Zuordnung Figur zu Gegnertyp: Eintragsname ("faflayer") gleich Figurkennung, sonst gleicher Ordner. Welche Figurkennung `create_enemy` bekommt, entscheidet der Kampf-Baustein (`CombatSink::enemy_character`).

Töne nach Dateinamen unter `sound/` (vermutet; alle 23 vorhanden, Test `magic_assets`): Feuer fireball/fireexp/firarea1, Eis iblaunch/iceplode/icea1, Leben lifeheal/liferes, Blitz lcast/lstrike1/thunstrk, Erde earth1/earthh1/eartha1, Säure acidl1/acidhit1/acida2, Zeit time1/slow/time2a, Licht lightbeam/lighthit/lightpt1 (Zaubern, Einschlag, Fläche).

## Effektskripte (`chars/fxscrdef.sct`)

Belegt (Test `magic_fx_scripts`): Skript 0 setzt acht Spielvariablen auf Listen von Effektskripten, zusammen 104: `area_fire` 5, `area_earth` 9, `area_light` 6, `area_acid` 11, `area_ice` 10, `area_lightning` 6, `char_gen` 20, `misc` 37. Ein Skript ist {Element, Befehle, -1 -1 -1}; das Element der sechs Flächenlisten ist bei jedem Skript das Element der Liste (1, 16, 128, 32, 2, 8). Befehle sind 3 Wörter {Befehl, Argument, Takt}, Befehl 6 ist 6 Wörter: so enden alle 104 Skripte genau mit -1 -1 -1, und die Takte steigen nie ab, wenn man die fünf Wörter nach Befehl 6 als Argumente ohne Takt liest (als Takt gelesen fielen sie in misc 14, 16, 18, 31, 36). Befehlszahlen: 0:17, 1:55, 2:37, 3:9, 4:37, 5:34, 6:21, 7:117, 8:17, 9:3, 10:15, 11:3, 13:46, 14:2, 16:8, 17:4, 18:2, 19:3, 20:1, 21:6, 22:6, 23:1, 25:1.

| Befehl | Deutung | Stand |
|---|---|---|
| 5 n | Ton n = (Satz << 16) \| Nummer in `sfxdefs.sct`: alle 34 treffen einen Eintrag (Test); die Namen passen zum Element: Blitzfläche "thunstrk" und "GROWELEC", Lichtfläche "LAREAPT2", Säure "ACIDA3", "ACIDPOP", char_gen "fadein", "tele5", "atrotel1", Feuer (Satz 79) "fireexp", "firewave" | Treffer belegt, Deutung als Ton vermutet |
| 7 n | Lichtstufe des Raums: Lichtfläche 0 steigt 1 bis 7 und fällt bis Takt 100 auf 1; misc 6 (Gewitter in den Regenräumen) 8, 4, 1, 10, 10, 9 ... 1; Blitzfläche 4 von 9 auf 1 in 16 Takten | Werte belegt, Deutung vermutet |
| 13 n | Ausblendstufe einer Figur 0 bis 7: char_gen 8 ("fade_chronicler", 48 Aufrufe) 0 bis 7 in 84 Takten, char_gen 6 und 18 nach "fadein" 7 bis 0 | Werte belegt, Deutung vermutet |
| 11 | steht nach dem Einblenden (char_gen 6, 9, 18), vermutet Ende | vermutet |
| übrige | 0 bis 4, 6, 8 bis 10, 14, 16 bis 23, 25; Argumente wie 196618 = (3 << 16) \| 10 sehen nach Paaren aus, Befehl 1 trägt 2 bis 54 (vermutet Nummern von Bildeffekten in der Exe) | offen, gelesen und übergangen |

Umsetzung: Licht über die Lichtstufe L, Bild mal 1 + 0,08 L über den Farbwürfel (eigene Wahl; Stufe 10 fast doppelt hell). Ausblenden ab Stufe 4 blendet die Figur aus (der Rasterer kennt keine Durchsicht, eigene Wahl); endet ein Skript ausgeblendet (Stufe 7), bleibt die Figur unsichtbar, solange sie da ist. Takt = Logiktakt (20/s, vermutet).

Welches Skript einer Flächenliste zu welchem Zauber und welcher Stufe gehört, ist offen; die Engine nimmt für Feuer, Erde, Eis, Säure, Licht Skript 0 und für Blitz Skript 4 (das einzige mit "thunstrk" und Lichtstufen).

## Skriptfunktionen

Bedient (Zahl der Fundstellen nach silver-sct func_refs):

| Nr | Name | Fundstellen | Umsetzung |
|---|---|---|---|
| 244 | `play_3d_fx(Name, Lage 1, Lage 2 oder 0, Zahl)` | 99 | Teilchen; Lage 1 ist eine Lage oder eine Liste von Zeigern auf Lagen (DRIP in gno/boilarea: 6 Quellen, belegt im Test), Lage 2 bei RAIN und SNOW zweite Ecke (aftsroad: {-1300, 1250, 1875} und {525, 1250, -3100}, belegt), bei SJET Richtung ({0, 100, 0}). Zahl: SJET 10 bis 60, FHOLE 20 als Dauer in Takten, sonst ohne Ende (vermutet) |
| 246 | `apply_effect_on_char(Liste, Nummer, 0, Figur)` | 138 | Effektskript; die Spielvariablen `*_fx_scripts` setzt die Engine auf eigene Kennungen (0x00b80000 + Liste), weil `fxscrdef.sct` nicht in die Raum-VM geladen wird |
| 232 | `play_tele_effect_at_pos(Lage, 0)` | 20 | Lichtblitz (xplode 13/14) und aufsteigendes blaues Funkeln, bis `remove_effect` |
| 64 | `set_door_particle_effect(Tür, Stärke, Art, Dauer)` | 15 | Funkeln an der Mitte der Türfläche, Art 0 bis 3 weiß, blau, grün, rot (eigene Wahl), Dauer -1 ohne Ende |
| 286 | `remove_effect(Kennung)` | 10 | keine neuen Teilchen mehr, die übrigen laufen aus |

Gesehen beim Durchspielen im Test (`magic_script_effects`, 600 bzw. 1.500 Takte): gno/boilarea DRIP (und SJET alle paar Sekunden), rain/aftsroad RAIN und nach Takt 600 plus 400 bis 600 Takten `apply_effect_on_char(misc_fx_scripts, 6)` (Gewitterblitz, Licht bis 1,8), verdante/burntedg FIRE, rain/aftsquar RAIN. Namen in allen Raumskripten laut silver-sct: RAIN (die meisten), SNOW, DRIP, FIRE, SJET, FHOLE, dazu MUSHGEN, MUSHACT, MRAIN, WISP, SILVORB, NEMDAVE, ORACLE, TOMB, CHIM, SPARK, FIRESPARK, FIREHOLE, FIREHOLEUP, ROCKFALL, WOLFSMOKE. Ohne eigenes Bild zeigen die übrigen ein allgemeines Funkeln.

Wie das Original die 3D-Effekte zeichnet, steht in keiner Datei (vermutet: fest in der Exe; `3d_fx.md` nennt Effekte, die in der GOG-Fassung abstürzen oder nichts tun). Zahl, Geschwindigkeit, Größe und Dauer der Teilchen sind eigene Wahl. Effekt-CHR außer den Geschossmodellen (etwa `chars/apocalyp`) rufen die Skripte nicht als Effekt auf; `apocalyp` ist eine Figur (Dämon, `docs/module-spieldaten.md`).

## Darstellung

- Billboards: Bild am Bezugspunkt des SPR-Bilds, Größe `scale` Raumeinheiten je Bildpixel (eigene Wahl je Effekt, 1,6 bis 12), also auf dem Schirm scale x Brennweite / Kameratiefe. Verdeckung je Pixel mit `RoomScene::visible` in der Kameratiefe des Effekts minus 48 Einheiten (Vorhalt wie beim Schatten). Fern nach nah gezeichnet. Figuren verdecken Effekte nicht (offen: der Z-Puffer der Figuren ist außerhalb von `RoomScene::draw` nicht zugänglich); Geschossmodelle laufen als Figuren durch `RoomScene::draw` und haben den Z-Puffer.
- Darstellungsarten am Bild: Mask (deckend: Felsbrocken, Eissplitter), Add (addiert: twinkle hat in 36 % der deckenden Pixel fast Schwarz um ein Leuchten, equipfx 24 bis 55 und xplode 13/14 ebenso; deckend wären es schwarze Scheiben), AlphaMap (alphaspr: belegt 18.874 von 19.082 deckenden Pixeln sind Stufen 0 bis 15, die übrigen 208 haben den Wert 255; `alphamap.sct` hat 8 Tabellen zu 16 Einträgen {a, r, g, b, Art}; Tabelle 0 Rot nach Gelb, Tabelle 4 Blau nach Weiß mit Art 3, Tabelle 2 schwarz mit Art 1). Gerechnet: Farbe mal a / 16 addiert, Art 1 dunkelt ab (vermutet; gemischt statt addiert wirkte die Feuerkugel am Bild stumpf braun). Was 255 in alphaspr bedeutet, ist offen (gezeichnet wie Stufe 15).
- Animationsprogramme der SPR über `ui::SpriteAnimPlayer` (Befehle `-1 n` Sprung, `-4` Halt, `-7` übergangen, `docs/module-oberflaeche.md`), 3 Animationstakte (60/s, vermutet) je Logiktakt. Ein einmaliger Effekt endet, wenn sein Programm hält: xplode 0 (8 Bilder, Verzögerung 4, `-4`) lebt 11 Logiktakte und zeigt die Bilder 0 bis 7 (Test `magic_effect_anim_ends`); Programme mit Schleife laufen, bis sie entfernt werden. In den 18 Effektblättern (666 Bilder) halten 49 von 107 Programmen, 58 sind Schleifen.
- Teilchen ohne Zustand: jedes Teilchen ist eine Funktion von (Saat, Nummer, Alter), gleiche Lage und gleicher Takt ergeben dasselbe Bild (Test). Regen fällt aus der Höhe der Ecken bis zum Boden darunter (`floor_height_at`).
- Farben über den Farbwürfel auf die Raumpalette, wie Schatten und Figuren (`docs/module-szene.md`).

### Bilder je Kugel (am Bild gewählt)

| Kugel | Geschoss | Einschlag | Hand (equipfx) | Fläche (Ring) |
|---|---|---|---|---|
| Feuer | alphaspr 0 mit Tabelle 0 | xplode 0 (Bilder 0 bis 7) | 0 | equipfx 0 bis 7 |
| Eis | Modell iceshard/icomet/wandbolt (sonst direct 40 bis 47) | direct 8 (56 bis 70) | 1 | direct 40 bis 47 |
| Leben | twinkle 8 bis 15 | Teilchen HEAL | 5 | twinkle 8 bis 15 steigend |
| Blitz | Strahl (Zickzack-Strich) | xplode 3 (Funken 9 bis 12) | 4 | direct 79 bis 86 und Striche von oben |
| Erde | Modell erock1 bis 3 (sonst direct 0 bis 7) | direct 119 bis 126 | 2 | direct 0 bis 7 springend |
| Säure | Modell acidbolt (sonst direct 87 bis 94) | equipfx 60 bis 63 | 8 | equipfx 60 bis 63 |
| Zeit | direct 111 bis 118 | twinkle 16 bis 23 | 3 | direct 111 bis 118 |
| Licht | Modell lightorb (sonst direct 48 bis 55) | xplode 13/14 | 6 | twinkle 0 bis 7 |

## Bedienung

Klassisch (Handbuch S. 13, 14; `MagicInput::Scheme::Classic`), nur wenn der primäre Held eine Kugel trägt, sonst gehört Strg plus Klick dem Kampf:

- Strg halten, Maus über einem Gegner: Hand mit rotem Schein (`mouse.spr` 34), Linksklick wirkt den Fernzauber auf ihn. Über dem Zaubernden: grüne Hand (33), Linksklick wirkt den Flächenzauber. Über dem Boden: Fernzauber auf den Punkt in Brusthöhe (eigene Wahl).
- F1, F2, F3: Stufe 1 bis 3 (höchstens die erreichte), 8: zuletzt benutzte Kugel.
- Die Kugel wählt das Kreismenü (Untermenü Kugeln, `ui::PieMenu`, `PieAction::Use`) mit `Command::select_orb`; das Kreismenü ist im Spiel noch nicht angebunden (Baustein Gegenstände).

Modern (`Scheme::Modern`, mit der modernen Steuerung oder dem Schalter `-magic-modern`): Strg plus 1 bis 8 wählt Kugel 1 bis 8 (die Ziffer allein wählt keine Kugel, mit Strg wählt sie weder einen Helden noch die vorige Waffe, Magie oder Fernwaffe), Q (`KeyAction::CastTarget`) wirkt den Fernzauber auf den nächsten Gegner im Blickkegel (90 Grad, 1.500 Einheiten), G (`KeyAction::CastArea`) den Flächenzauber, F1 bis F3 die Stufe. Q und G sind änderbar, E hält nur den Schild. Eigene Belegung. Test `magic_input`.

Aufruf: `silver.exe -data <spiel> -game palace/s_throne -orbs 0,1,3,4 [-orb-level 1..3] [-enemy fsgrunt:450,-1300] [-magic-modern]`. `-orbs all` gibt alle acht, die erste wird ausgerüstet; `-enemy name:x,z` (mit der Nummer aus `chartemp.sct` statt des Namens auch mit deren KI-Stufe) legt einen Gegner auf den Boden an (Prüfhilfe). Eingabeskript zusätzlich: `ctrlclick,x,y` (Klick mit Strg), `orb,n[,stufe]` (Kugel wählen), `key,f1` bis `key,f8`, `ctrl,1` und `ctrl,0` um `key,1` (Strg plus Ziffer).

## Für den Spielstand

Alles in `MagicSystem` ist einfache Daten ohne Zeiger auf Bilddaten (Kennungen und Takte sind Logikwerte):

- dauerhaft: `owned_` (Kugeln der Gruppe), `uses_` (Einsätze je Kugel, daraus die Stufe), `heroes_` je Held (`HeroMagic`: ausgerüstete Kugel, gewählte Stufe je Kugel, Bruchteil der Magieerholung, `ready_tick`, `last_orb`); Mana selbst steht in `Actor::mp`/`mp_max`.
- Stand: im Spielstand seit Version 4 (`MagicSystem::write_state`); `dying_` ist seit der Zusammenführung mit dem Kampf nur noch für Sessions ohne `CombatSystem` belegt (der Tod steht in `Actor::dead` und im Kampfzustand, Spielstand Version 5).
- im Raum, mit Dauer: `effects_` (`Effect`: Art, Bild als Blattname/Animation/Bilder/Art/Tabelle/Größe, Emitter mit Name, Lagen, Richtung, Zahl, Halbmesser, Saat, Dauer, Lage, Figur, Versatz, Start, Ende, Effektskript als Liste und Nummer), `projectiles_`, `pending_` (Zauber zwischen Animation und Abschuss), `dying_` (Figur, Takt des Verlassens), `slowed_` (Figur, Ende) zusammen mit `Actor::time_scale`, `enemy_ready_`.
- Zufall: `rng_` (xorshift64), `next_` (nächste Effektkennung).
- nicht speichern: `events_` (Prüfhilfe), `look_ticks_` und `sprites_` (Zwischenspeicher, aus den Daten neu ableitbar).

Die Raumeffekte entstehen beim Betreten neu aus den Raumskripten; ob ein Spielstand sie mitnimmt oder neu startet, entscheidet der Spielstand-Baustein.

## Bildbelege

Im Bilderordner der Karte, Entwicklungsrechner, 640 x 480, mit `-input` erzeugt (Aufrufe im Abschnitt Bedienung):

| Datei | Inhalt |
|---|---|
| `magie-feuer-fern` | palace/s_throne: Feuerkugel (alphaspr, Tabelle 0) fliegt vom Zaubernden zum Grunt links |
| `magie-feuer-einschlag` | Einschlag xplode 0 am Grunt |
| `magie-eis-fern` | Eissplitter (Modell iceshard.chr) auf dem Weg zum Grunt rechts, der linke liegt besiegt |
| `magie-blitz-fern` | Blitzstrahl auf den Wicht, Funken am Ziel, Eisbrocken am rechten Grunt |
| `magie-erde-fern` | Erdgeschoss (erock1.chr) fliegt zum Wicht; das Modell ist lang gestreckt und liegt in Flugrichtung (am Bild ein Felsstrang), ob das Original es so dreht, ist offen |
| `magie-feuer-flaeche-1`, `magie-feuer-flaeche-2` | Feuerring (Halbmesser 650) wächst um David, drei Grunts getroffen, Flammen vorn von den Säulen verdeckt |
| `magie-raum-regen-blitz` | rain/aftsroad: Regen aus `play_3d_fx("RAIN")` und Gewitterblitz aus `apply_effect_on_char(misc_fx_scripts, 6)` (Lichtstufe) |
| `magie-raum-regen` | rain/aftsroad: derselbe Regen ohne Blitz zum Vergleich |

## Belegt, vermutet, offen

Belegt: Aufbau der Effektskripte (104, Befehlslängen, steigende Takte), Ton-Befehl trifft sfxdefs mit passenden Namen, Alpha-Tabellen und Stufen in alphaspr, Zahl der haltenden und schleifenden Animationsprogramme, Geschossmodelle und Zaubertöne vorhanden, Argumente der Raumskripte (DRIP-Liste, RAIN-Ecken), 21 Gegnertypen mit Kugel, Kosten aus weapons.sct.

Vermutet: Lichtstufe (Befehl 7), Ausblenden (13), Ton (5); additive Darstellung der Leuchtbilder; Bedeutung von a und Art der Alpha-Tabellen; Halbmesser aus damage.sct Wort 6; Geschossmodell je Stufe; Töne nach Dateinamen; Zauberanimationen fcast und areablst; Dauer- und Zahlargument von `play_3d_fx`; 60 Animationstakte je Sekunde.

Eigene Regel: Geschwindigkeit, Trefferradius, Abklingzeit, Heilwerte, Verlangsamung, Gegner-KI, Tod, Größe und Aussehen aller Effekte, Teilchen der 3D-Effekte.

Offen: übrige Befehle der Effektskripte; welches Skript einer Flächenliste zu welchem Zauber und welcher Stufe gehört; Wert 255 in alphaspr; Nachspann der Maskenbilder (Kantenglättung?) wird nicht genutzt; Verdeckung von Effekten durch Figuren; wie das Original die 3D-Effekte zeichnet; die Boss-Routinen, die blaue Kugeln auslegen (`docs/module-gegenstaende.md`); automatisches Feuern F5 bis F8 (Handbuch S. 9); Lauf auf dem XP-Testrechner (in der Werkstatt).
