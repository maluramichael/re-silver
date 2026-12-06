# Modul Spiel: Spielkern (Meilenstein 4, Grundgerüst Meilenstein 8)

Stand 02.12.2026, GOG-Fassung 1.23 deutsch. Der Spielkern verbindet die gelesenen Bausteine (Raumarchive, Laufnetz und Ausgänge, Skript-VM, Figuren, Raumanimationen, Ton, Oberfläche) zu einem spielbaren Ablauf: neues Spiel, Raum mit seinen Skripten, David läuft per Klick, Gruppe folgt, Raumwechsel über Ausgänge. Code: `engine/game/`, Ansicht `app/game_app.h/.cpp`, Test `tests/test_game.cpp` (Filter `game_`).

"Belegt" heißt: steht im Test oder ist an den Spieldaten geprüft (Zahlen genannt). "Vermutet" heißt: Deutung ohne Gegenprobe am Original. "Offen" heißt: unbekannt, der Kern trifft eine benannte Annahme.

## Quellen

- Spieldaten: `levels/levels.sct` (Raumtabelle), Raumskripte, `chars/anims/gen_anim.sct`, `chars/<figur>/<figur>.sct`, ANM-Köpfe, SMK-Köpfe, `sound/sfxdefs.sct`.
- silver-reversing-sct (nadavshemesh, ohne Lizenz, nur gelesen): `docs/catalog/functions.md`, `func_refs/*.md`, `characters.md` (Vorsilben h/n/f), `gamevars.md`, die Übersetzungen `out/davhouse.tsct`, `boilintr.tsct`, `imp.tsct`, `david.tsct`, `gen_anim.tsct`, `levels.tsct` zum Verständnis. Nichts übernommen.
- Handbuch der GOG-Fassung (`manual.pdf`): Einleitung S. 3 (David lebt mit Jennifer in Verdante, der Großvater übt mit ihm das Schwert), Steuerung S. 5 und 6, Gruppe S. 5 ("Secondary characters will follow the primary hero").
- Erhebungen mit Python über silver-sct `out/*.tsct` und die Spieldaten (Skripte im Scratchpad, nicht im Repo): Wartezeiten nach `play_char_anim`, Figurenkennungen in `create_char`.

## Aufbau

| Datei | Inhalt |
|---|---|
| `engine/game/command.h` | `Command`: Eingabe an die Logik als Befehlsobjekt (gehen zu Punkt, bewegen in Richtung, anhalten, Ausgang, Aktion, Heldenwahl) |
| `engine/game/input.h/.cpp` | `InputScheme` (austauschbar), `ClassicInput` (Handbuch S. 6), `InputFrame`, `Hover`, `exit_at`, `output_to_background` |
| `engine/game/game_session.h/.cpp` | `GameSession`: Raum, Gruppe, Figuren (`Actor`), Takt, Kamera, Raumwechsel, `state_hash` |
| `engine/game/game_api_impl.h/.cpp` | `GameApiImpl`: GameApi der Skripte für Figuren, Laufen, Räume, Ausgänge, Raumzustand, Ton, Musik, Raumanimationen, Kamera |
| `engine/game/room.h/.cpp` | `Room`: Archiv, Raumdaten, Laufnetz, Ausgänge, Raumskript eines Raums |
| `engine/game/animation_set.h/.cpp` | VORLÄUFIG: `CharacterLibrary`, `resolve_animations` (Figur zu Modell und Bewegungsanimationen) |
| `engine/game/sinks.h` | `AudioSink`, `CombatSink`, `ItemSink`, `DialogSink` mit Grundfassungen |
| `engine/world/navigation.h` | neu: `NavMesh::slide` (Gleiten am Rand ohne Wegsuche, für das Bewegen in Richtung) |
| `app/game_app.h/.cpp` | `-game`: Fenster, feste Taktrate, Zeichnen, HUD, Mauszeiger, Ton, Eingabeskript |

`engine/game` bindet keinen Windows-Kopf ein (nur `core/file` für Dateien, das selbst Win32 kapselt). Abhängigkeiten: `game` → `script`, `world`, `assets`, `scene` (nur `largest_floor_center`), `video` (nur SMK-Kopf). Die Darstellung liegt in `app/`.

## Wo ein neues Spiel beginnt

Neu (Meilenstein 8, `docs/module-handlung.md`): ein neues Spiel beginnt mit dem Vorspiel in `verdante/dockside` Zustand 1 ohne David; dessen Skript schickt per 230 nach `verdante/davhouse` Zustand 1, und dort gilt alles Folgende (vermutet aus der Skriptlogik, Begründung in `docs/module-handlung.md`). `GameSession::start_in(GameSession::kHomeRoom)` startet wie bisher direkt in davhouse act1.

Belegt: davhouse act1 beginnt mit `room_state` 1.

- `levels/levels.sct` hat je Raum 16 Wörter (Name, 15 Wörter, `docs/module-navigation.md`). Das Wort an Versatz 8 ist in allen 397 Tabellenräumen 1 (Test `game_new_game`), und `room_state` liegt laut silver-sct `gamevar.c` an `scene_info_p` + 8. Vermutet: `scene_info_p` zeigt genau auf diesen Satz, die Wörter sind die Anfangswerte der Raumzustände. Der Kern legt deshalb beim neuen Spiel alle 15 Wörter je Raum als Raumfelder an (`GameSession::init_scene_fields`).
- `davhouse.sct` Skript 0 ruft bei `room_state` 1 das Skript, das `log_string("act1")` schreibt, David mit `create_char(&init_position, "HDAVID", 75, 13)` anlegt, den Großvater mit `create_enemy(98, ...)`, die Musik `dfight` startet und David zum Großvater gehen lässt; `door_restriction_p` sperrt die Ausgänge 0 und 1. Kein anderer Raum legt David mit `create_char` an (Erhebung: nur `HDAVID` in davhouse, sonst `get_char_handle(65536)`).
- Handbuch S. 3: David lebt in Verdante, der Großvater übt mit ihm das Schwert. Die Musik `dfight` und der Großvater als Gegner passen zu einer Übungsszene.
- Andere Räume setzen den Zustand von davhouse weiter (davinner auf 2, h_orout auf 5) über Funktion 278 (silver-sct `func_116`, hexadezimal), davhouse kennt die Zustände 1 bis 6.

Offen: ob vor davhouse noch etwas läuft (Intro `intro.avi`, Text des Chronisten); wo das Original den Startraum festlegt (in keinem Skript gefunden, vermutet in der Exe).

## Taktrate

Feste Logiktaktrate 30 je Sekunde (`kTicksPerSecond`, belegt an der Original-Exe, siehe unten). Ein Takt = ein Bild der Figurenanimationen = ein Durchlauf von Skript 1, `script_time`, `scene_counter` und `time` zählen Takte.

- Belegt, dass die Skripte in Animationsbildern warten (Erhebung über alle `play_char_anim` mit folgendem `is_local_timer_greater_than`, 39 Fälle): `pfew.anm` hat 22 Bilder, davhouse und screen6 warten 20; `tyrosumn.anm` 42 Bilder, Wartezeit 40; `stepb` 40 Bilder, 5 oder 10 (Unterbrechung). Die Wartezeiten liegen also in der Einheit der Animationsbilder knapp vor deren Ende. Damit ist ein Logiktakt ein Animationsbild.
- Belegt (Karte 3365, Rennen zu langsam): 30 Takte je Sekunde. In der GOG-Exe (silver.exe 1.23, SHA-256 0fa0b607...) ruft die Hauptschleife (0x4a9f90) je Durchlauf einmal die Zustandsmaschine `FUN_004a7f30` (ein Zustand je Aufruf, keine Zeitschritte) und dann `FUN_004a7720` (Zeichnen). Das wartet nach dem Tausch der Bilder auf die Mindestzeit je Bild `DAT_006bcbb0`, Startwert 0x21 = 33 ms (also höchstens 30,3 Bilder je Sekunde); ein Schalter der Befehlszeile (Text bei 0x6af6f8) setzt sie auf 0. Vorher stand hier 20 Takte je Sekunde (vermutet), alles lief um ein Drittel zu langsam. Folge: `walk.anm` legt 228 Einheiten in 30 Bildern zurück, David ist 231 groß, also 228 Einheiten je Sekunde (ein Körper je Sekunde), Laufen 20,5 je Takt = 616 je Sekunde. Offen: ob das Original auf langsamen Rechnern weniger Takte schafft (ja, ohne Zeitausgleich, vermutet) und ob einzelne Zustände eigene Zeitgeber haben. Test `game_speed_per_second`. Die Raumanimationen (SMK) laufen mit ihrer eigenen Bildrate aus dem Kopf, gerechnet in Takten. Die Raumanimationen (SMK) laufen mit ihrer eigenen Bildrate aus dem Kopf, gerechnet in Takten.
- Folgerung: Raumgeräusche in `boilarea` Skript 4 kommen alle 100 bis 200 Takte, also alle 5 bis 10 s (plausibel, nicht geprüft).

Die Ansicht rechnet die Logik nach der Uhr (höchstens 10 Takte nachholen) und zeichnet so oft wie möglich. Mit `-input` läuft genau ein Takt je Bild (reproduzierbar, Uhr nur zum Bremsen).

## Figuren (`Actor`)

Lage (Fußpunkt in Raumkoordinaten), Blickrichtung (Grad, 0 = +z, 90 = +x wie `RoomScene`), Weg (Bodenpunkte aus `NavMesh::find_path`), Zustand Stehen, Gehen, Laufen, Aktion, laufende Animation und Bild, Lebens- und Zauberpunkte (aus dem Figurenskript, vorläufig). Die Logik bewegt die Figur selbst; die Darstellung schaltet die Fortbewegung in Knoten 0 ab.

- Geschwindigkeit: Fortbewegung von Knoten 0 je Bild der Geh- bzw. Laufanimation (David: `walk.anm` 7,6, `run.anm` 20,5 Einheiten je Takt; Test `game_characters` und `game_walk`: 2.798 Einheiten Weg in 367 Takten, erwartet 368). Vermutet passend dazu: `character_stats_p` + 48 ist bei David und Albert 228, beim Wicht 150 (Schrittlänge eines Gangzyklus).
- Kennungen: Figuren `0x00c00000 + 16 n`, David hat die Figurnummer 65536 (belegt über `get_char_handle(65536)` in den Skripten und silver-sct `characters.md`); andere Figuren bekommen eigene Nummern ab `1000 << 16`, die echten Nummern aus `charstat.sct` liefert engine/gamedata (offen).
- Gruppe: bis 3 Helden, gewählt (blau) und primär (grün, Handbuch S. 5). Nicht primäre Helden folgen dem primären in 160 bis 260 Einheiten Abstand (eigene Wahl). Befehle bewegen den primären Helden.

### Figur zu Modell und Animation (vorläufig)

`resolve_animations` / `CharacterLibrary`, austauschbar, bis engine/gamedata Werte aus `charstat.sct` und `chartemp.sct` liefert:

- Modell: Kennung ohne Vorsilbe h/n/f/b/i, ohne angehängte `.`, `!`, `*` und Ziffern ergibt `chars/<name>/<name>.chr` (Test: HDAVID, nimp, NJANITOR, htyronis., nrebel1, nrebel!, btreasure9). Erhebung über alle `create_char` in silver-sct `out/`: 183 Kennungen, 168 mit der einfachen Regel, die übrigen sind `i...` (Gegenstände) und Kennungen mit `!`/`*`, die die erweiterte Regel trifft.
- Bewegung: allgemeine Tabelle aus `chars/anims/gen_anim.sct` (Skript 0 setzt `general_movement_anims_table_p`; Einträge zu 5 Wörtern; belegt im Test: Ereignis 0 `UStand`, 2 `Walk`, 8 `Run`, 165 Einträge), ersetzt durch die Figurentabelle aus `chars/<name>/<name>.sct` (Skript 1 setzt `override_movement_anims_table`; Einträge zu 6 Wörtern Name, Ereignis, ...; belegt: der Wicht nimmt `impish` für Ereignis 0). `load_char_anim` ersetzt Ereignis 0 je Figur (davhouse: `stdstill` für HDAVID). Datei erst im Ordner der Figur, dann in `chars/anims`.
- Werte: HP und MAGIC aus Skript 0 der Figurendatei (`character_stats_p` + 28, + 32; David 96 und 37, Test).
- Offen: welche der 165 Ereignisse sonst gelten (Wenden, Anlaufen, Treffer), Waffen an der Hand, Gegnertypen von `create_enemy` (Gegner ohne Zuordnung sind unsichtbar, haben aber Lage und Weg).

## Skriptfunktionen

Bedient von `GameApiImpl` (Bedeutung nach silver-sct, vermutet, wo nicht anders gesagt):

| Gruppe | Funktionen | Annahmen |
|---|---|---|
| Figuren | 147 `create_char`, 24 `char_walk_to`, 26 `char_walk_to_pos`, 32/34 laufen/gehen, 35 `char_approach_char_pos`, 37 `is_char_standing`, 53 `char_turn_to_pos`, 95 `char_stop`, 102/105/22 Figurnummern, 103 `get_char_pos`, 112 `get_david_char`, 114 `get_selected_hero`, 119 bis 121 Lage, 168 `is_char_at_pos`, 178 `remove_char`, 183 `load_anim`, 187 `load_char_anim`, 198 `fly_to_pos`, 227 `chars_face_opposite`, 267 `char_teleport_to_pos`, 300 `play_char_anim`, 304/305 folgen | "HDAVID" holt David aus der Gruppe; andere `h`-Kennungen ohne Punkt kommen in die Gruppe; stehend = kein Weg und keine Einmal-Animation; `get_char_pos` liefert einen Zeiger, den nur andere Funktionen auflösen (alle Fundstellen geben ihn weiter); `fly_to_pos` gerade Linie ohne Laufnetz; Helden werden von `remove_char` nicht entfernt (eigene Wahl) |
| Wegpunkte | 8 `create_waypoint`, 16 `add_waypoint_to_char`, 63 `clear_char_waypoints` | Liste je Raum, Index aus `add_waypoint_to_char` (courtyrd: 0 bis 3 nach vier Punkten); Figur geht die Punkte reihum ab |
| Raum | 44 `char_exit_door`, 160 `play_2d_anim`, 7/216 Raumgedächtnis, 278 Zustand eines anderen Raums, 279 `set_scene_overwrite_act` | 160: Lage `SMACKER_X/Y` (belegt, `docs/module-video.md`), Wiederholen bei Argument 2 ungleich 0; 279 nur protokolliert (offen) |
| Ton | 162 `play_loaded_sound`, 189 `load_sound_set`, 200 `play_bgm`, 88 `stop_bgm`, 284, 293 | `play_bgm` gibt 1 zurück, wenn das Stück wechselt, 0 bei gleichem Namen (davhouse: `if(play_bgm("VERDANTE"))`); Kennungen vergibt die Logik |
| Kamera | 255 `force_scroll_to_pos`, 94 `is_not_force_scrolling` | Zwangsrollen 16 Pixel je Takt, danach folgt die Kamera wieder dem Helden |
| Sonstiges | 273/118 Eingabesystem, 205 `log_string` | Eingabesystem nur gemerkt; ob 2 die Spielereingabe sperrt, ist offen |
| Gegenstände | 6, 48, 96, 97, 154, 174 bis 176, 181, 182, 184, 202, 229, 247, 249 über `ItemSink` an `ItemSystem` | `docs/module-gegenstaende.md` |
| Dialoge | 75 und Verwandte über `DialogRunner` | `docs/module-dialoge.md` |
| Kampf | 1, 2, 13, 15, 19, 25, 47, 55, 67, 72, 81, 92, 129, 150, 151, 199, 210, 214, 263, 266 über `CombatSystem` (Funktionen ohne eigene Methode erst an `CombatSink::script_call`, 174 ohne Gegenstände-Baustein ebenfalls) | `docs/module-kampf.md` |

Alles andere geht an `NullApi::unhandled` (zählt, Standardwerte, Zufall und Zeitgeber aus `engine/script/null_api.h`) und erscheint am Ende im Log (`Skriptfunktionen ohne Umsetzung`). Die Platzhalter zählen dort mit. Häufig ohne Umsetzung (30 Räume je 100 Takte: 2.011 Aufrufe): 138, 211 (Zufall, absichtlich NullApi), 297/213 (Zeitgeber, NullApi), 13, 19, 106, 288.

Raumzustand: `GameVars` lebt über das ganze Spiel; Raumfelder je "gebiet/raum". Beim Betreten setzt der Kern `door_restriction_p` auf 0 (eigene Wahl: der Zeiger zeigte sonst in die Daten des vorigen Raums), `scene_counter` und `time` zählen je Takt (vermutet).

## Ausgänge und Raumwechsel

- Klick auf einen Ausgang: der primäre Held geht zur Schwelle (`RoomExit::walk_to`), dort wechselt der Raum zu `RoomExit::target`, Ankunft durch `target_exit`: Start bei Türsatzpunkt B, Weg nach C (`find_arrival`, vermutet in `docs/module-navigation.md`). Gefährten stehen versetzt dahinter. Test `game_exit`: alle drei Ausgänge von gno/boilarea führen in ihr Ziel, David steht danach an C (Abstand 0).
- Ablauf: Skript 2 des alten Raums, Raumgeräusche aus (Musik läuft weiter), Figuren außer der Gruppe entfernt, Raumanimationen und Wegpunkte geleert, neue VM, Gruppe gesetzt, Skript 0 des neuen Raums.
- Gesperrt (Handbuch S. 6, Tür mit Sperrzeichen): Ausgangsnummer in der Liste an `door_restriction_p` (Wörter bis -1; davhouse act1 `{0, 1, -1}`, Test) oder Ziel nicht in levels.sct. Ein Klick darauf tut nichts.
- Befund: in gno/boilarea führt der Weg zum linken Ausgang (screen1) über 3.284 Einheiten um den Kessel herum, obwohl die Tür im Bild nahe liegt; ob der Steg links wirklich nicht begehbar ist, ist offen (Laufnetz, `docs/module-navigation.md`).

## Eingabe und Befehle (Koop-Vorarbeit)

Die Logik kennt nur `Command` (Raumkoordinaten, nicht Bildschirm). `ClassicInput` übersetzt nach Handbuch S. 6: Linksklick auf den Boden geht (Mausstrahl auf die Böden), Doppelklick (0,4 s, 8 Pixel, eigene Wahl) läuft, Klick auf eine Türfläche (projiziertes Polygon, 6 Pixel Rand) geht hinaus, 1 bis 3 wählt (mit Alt hinzufügen), `'` wählt alle, Tab macht den nächsten gewählten zum primären Helden, Klick auf ein Porträt wählt (über `ui::Hud`). Strg plus Klick und die Mausgesten des Kampfs, dazu `ModernInput`: `docs/module-kampf.md` (Steuerung). Test `game_input`, `game_party`.

Determinismus (Test `game_determinism`): zwei Läufe mit derselben Befehlsfolge (gehen, laufen, Ausgang) ergeben denselben `state_hash` (Raum, Takt, Figuren auf 1/16 Einheit, Gruppe, Ausschnitt, alle globalen Spielvariablen, Musik, Raumanimationen); eine andere Folge einen anderen. Zufall kommt nur aus dem festen Generator der NullApi.

### Vorbereitet: modernes Steuerschema (02.12.2026)

Kommt später: WASD relativ zur Kamera, Umschalt rennt, Aktionstasten für Schlag, Schwünge, Ausfall, Ausweichen, Schild, Zauber, ohne Klicken und Mausschwingen. Vorbereitet ist:

- `Command::Kind::MoveDir` mit Richtung in der Bodenebene und Anteil der Geschwindigkeit (`run` für Rennen), je Takt zu wiederholen; die Logik bewegt ohne Wegsuche über `NavMesh::slide` (Zielpunkt auf einem Boden höchstens 40 Einheiten über oder unter der Figur, sonst nur x oder nur z: Gleiten an Wänden). Test `game_walk`: 40 Takte nach +x bewegen David 304 Einheiten, er bleibt auf dem Boden.
- `Command::Kind::Action` mit `Command::Action` (Slash, SwipeLeft, SwipeRight, Lunge, Backslash, Special, Dodge, Shield, Cast) und optionaler Zielfigur; ohne Ziel soll die Logik den nächsten Gegner im Blickkegel wählen. Heute geht die Aktion an `CombatSink::attack`.
- `InputScheme` ist die austauschbare Schnittstelle; ein `ModernInput` braucht nur `update(InputFrame, GameSession, Befehle)`. Kamerarelative Richtung: aus `room().projection` (rechts, vorn in die Bodenebene gelegt).

### Vorbereitet: Breitbild und 4K

- `Viewport` (Sichtfenster in Hintergrundpixeln) ist ein Parameter der Session (`set_viewport`), keine feste 640 x 480 in der Logik: Ausschnitt, Heldenmitte (Hälfte der Breite, 55 % der Höhe) und Zwangsrollen rechnen mit ihm. Räume schmaler oder niedriger als die Sicht stehen mittig (negativer Ausschnitt = Rand).
- `InputFrame::output_w/h` ist die Ausgabegröße; `output_to_background` rechnet Ausgabepixel über Sichtfenster und Ausschnitt in Hintergrundpixel um, Ausgabe und Sicht dürfen abweichen (Vergrößerung).
- HUD: `ui::Hud` liegt oben links (Lage relativ zum Rand), der Mauszeiger an der Maus. `RoomScene::draw` zeichnet in einen Surface beliebiger Größe.
- Heute: Ausgabe und Sicht 640 x 480 in `app/game_app.cpp` (`out_w`, `out_h`), Fenster `-scale`.

## Ansicht `-game`

```
silver.exe -data <spiel> -game                         neues Spiel (verdante/davhouse)
silver.exe -data <spiel> -game gno/boilarea [-arrive n] [-hero hsekune -hero hjug] [-mute]
silver.exe ... -input "wait,0.5;click,200,330;wait,1;shot,a.bmp;dclick,480,330;move,548,206;key,2;key,tab;quit"
```

- Zeichnen: eigenes Raumarchiv für die Darstellung (die Raumanimationen werden in den Hintergrund geschrieben, Farben über den Farbwürfel auf die Raumpalette, dann zeichnet `RoomScene` Figuren mit Verdeckung darüber), Figuren aus CHR und ANM, Pose aus dem Animationsbild der Logik, Schatten. HUD aus `ui::Hud` (Porträts: David `c_ports` 2, Sekune 3, Jug 4 wie in der Oberflächen-Demo, vermutet), Mauszeiger Pfeil, Ausgang (Bild 11), gesperrter Ausgang (Bild 10).
- Ton: `AudioSink` über `AudioDevice` und `sound/sfxdefs.sct` (Wort 3 als Lautstärke, 100 = voll, vermutet), Musik über `play_music` (Vorspann und Schleife, `docs/module-ton.md`).
- Eingabeskript `-input`: Ereignisse getrennt durch `;`, Koordinaten in 640 x 480, `wait,s` (Sekunden zu 30 Takten), `click,x,y`, `dclick,x,y` (zweiter Druck 2 Takte später), `rclick,x,y`, `move,x,y`, `key,1|2|3|tab|quote|esc|space|<zeichen>`, `shot,datei.bmp`, `quit`. Ein Takt je Bild, also reproduzierbar.
- Log (`silver.log`): Ausgänge mit Lage im Bild, Figuren mit Modell und Lage beim Betreten, jeder Befehl, Raumwechsel, am Ende Zähler der bedienten, an Platzhalter gegebenen und unbekannten Skriptfunktionen.

## Bildbelege

Im Bilderordner der Karte (BMP und PNG), Entwicklungsrechner, 640 x 480, alle mit `-input` erzeugt:

| Datei | Inhalt |
|---|---|
| `spiel-neu-start`, `spiel-neu-6s`, `spiel-neu-12s` | neues Spiel: David erscheint oben links an `init_position` von davhouse (act1), geht die Treppe hinab zum Großvater; Raumanimation davhouse; HUD mit Davids Porträt |
| `spiel-ausgang-gesperrt` | davhouse act1: Mauszeiger über Ausgang 0 zeigt die Tür mit Sperrzeichen |
| `spiel-klick-gehen`, `spiel-doppelklick-laufen` | gno/boilarea: Klick auf den Boden, David geht; Doppelklick, David läuft |
| `spiel-ausgang-symbol`, `spiel-weg-zum-ausgang`, `spiel-raumwechsel-goingdwn` | gno/boilarea: Ausgangssymbol über der Tür rechts, Doppelklick, David läuft hin, Raumwechsel nach gno/goingdwn (Ankunft rechts) |
| `spiel-raumwechsel-screen1` | gno/boilarea nach Klick auf den linken Ausgang: David ist nach 8 s erst am Fuß der Rampe (Umweg, siehe oben) |
| `spiel-bewohner-verdante-burntedg` | verdante/burntedg: der Bürgermeister (NMAYOR, `create_char`) im Wald, dazu 4 unsichtbare Gegner aus `create_enemy` |
| `spiel-gruppe-folgt`, `spiel-gruppe-held2` | gno/boilarea mit `-hero hsekune -hero hjug`: drei Porträts, alle gewählt, Gefährten folgen; Taste 2 macht Sekune zur primären (grüner Rahmen), sie geht auf Klick |
| `spiel-probe-*` | Erkundung: Räume beim Betreten (h_campbt mit Schmetterlingen, veranda, aftsquar, barroom, boilintr mit dem Hauswart von oben) |

## Belegt, vermutet, offen

Belegt (Test oder Daten): Startraum davhouse mit `room_state` 1 aus levels.sct in allen 397 Räumen; Skripte warten in Animationsbildern; allgemeine Bewegungstabelle aus gen_anim.sct und Figurentabellen; Modellordner zu den Skriptkennungen; Gehgeschwindigkeit aus der Fortbewegung der Animation; Gehen erreicht das Ziel auf dem Laufnetz ohne Schritt neben den Boden; Raumwechsel mit Ankunft an Türsatz C; 30 zufällige Räume je 100 Takte ohne Ausnahme; Determinismus; gesperrte Ausgänge über `door_restriction_p`.

Vermutet: Wörter der Raumtabelle als Anfangswerte der Raumfelder; Bedeutung der bedienten Funktionen nach Katalog (Tabelle oben); Rückgabe von `play_bgm`; Wiederholen bei `play_2d_anim`; Lautstärke in sfxdefs Wort 3; Porträtwahl.

Offen: Startraum in der Exe und was davor läuft; echte Figurnummern (charstat.sct, engine/gamedata); Nullrichtung und Drehsinn der Gradzahlen in `create_char`; Bedeutung von Eingabesystem 2 und 4, `set_scene_overwrite_act`, Funktion 138, 13, 19, 106, 288; Merker (viertes Argument) von `play_2d_anim`; Umweg in gno/boilarea; Lauf auf dem XP-Testrechner (in der Werkstatt).

## Nächste Schritte

1. engine/gamedata anbinden (Spieldaten liegen vor, `docs/module-spieldaten.md`): `resolve_animations` und die Figurnummern ersetzen, `CombatSink::enemy_character` mit der Gegnertabelle füllen.
2. Dialoge: erledigt (`docs/module-dialoge.md`); Skript 1 läuft während des Dialogs weiter, Eingabesystem 4.
3. Kampf: erledigt und mit Dialogen, Gegenständen, Magie und Spielstand zusammengeführt, `docs/module-kampf.md` (Figuren aus engine/gamedata, Übungskampf in davhouse mit echten Dialogen bis zum Skriptende, ein Weg für Schaden, Heilung und Tod, Ausrüstung der Helden aus dem Rucksack, Kampfzustand im Spielstand Version 5, Spielablauf mit Lebensbalken, Angriffszeiger, Steuerschema aus den Einstellungen und Game Over). Offen dort: Gegnergeneratoren, KI-Tabellen.
4. Gegenstände, Kreismenü und Inventar an `ItemSink`: erledigt, `docs/module-gegenstaende.md`.
5. Modernes Steuerschema und Breitbild nach den Vorbereitungen oben.
