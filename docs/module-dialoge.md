# Modul Dialoge: Gespräche im Spiel

Stand 02.12.2026, GOG-Fassung 1.23 deutsch (Build 22789). Baut auf dem Spielkern (`docs/module-spiel.md`), dem Dialogfenster (`docs/module-oberflaeche.md`, Abschnitt Dialoge), der Sprachzuordnung (`docs/module-ton.md`) und der Skript-VM (`docs/module-vm.md`) auf. Code: `engine/game/dialog_runner.h/.cpp`, `engine/game/dialog_codes.h/.cpp`, Darstellung `app/game_dialog.h/.cpp`, Test `tests/test_dialog.cpp` (Filter `dialog_`).

"Belegt" heißt: steht im Test oder ist an den Spieldaten und Skripten gezählt. "Vermutet" heißt: Deutung aus den Fundstellen ohne Gegenprobe am laufenden Original. "Offen" heißt: unbekannt, die Engine trifft eine benannte Annahme.

## Quellen

- Spieldaten: alle `levels/<gebiet>/<raum>/<raum>.eng` und `levels/global/global/global.eng` (Format `engine/assets/dialog.h`), alle Raumskripte `<raum>.sct`, `chars/charstat.sct`, die Sprach-WAV in den Raumordnern.
- silver-sct (nadavshemesh, ohne Lizenz, nur gelesen): `docs/catalog/functions.md` und `func_refs/*.md` für die Funktionen 74, 75, 92, 101, 109, 110, 171, 219, 223, 264, 268, 269, 295; `docs/catalog/characters.md` (Spalte "Dialog ID"); die Übersetzungen `out/boilintr.tsct`, `burntedg.tsct`, `dockside.tsct`, `cld_rd_3.tsct`, `h_camptp.tsct`, `rayalley.tsct`, `tavern01.tsct`, `vivhouse.tsct`, `charstat.tsct` zum Verständnis. Nichts übernommen, nichts ausgeführt.
- Handbuch der GOG-Fassung (`manual.pdf`): S. 15 "Speaking with characters" (Mauszeiger wird zum Mund, Linksklick spricht, Klick oder Leertaste blättert), "Organising your party" (Gefährtenwahl mit Porträts, rotes Kreuz, Haken), S. 16 "Buying items" (Händler), S. 14 Taste "Skip Dialogue: Space Bar".
- Erhebungen mit Python über die ENG und die silver-sct-Übersetzungen (Skripte im Scratchpad, nicht im Repo); die tragenden Zahlen prüft der Test mit eigenem C++ über die echten SCT.

## Aufbau

| Datei | Inhalt |
|---|---|
| `engine/game/dialog_runner.h/.cpp` | `DialogRunner`: Dialogzustand der Session (Phase, Thema, Schritt, BREAK, Antwort, Auslöser, Themenwahl, Sprache, Gefährtenwahl), Klick auf Figuren |
| `engine/game/dialog_codes.h/.cpp` | VORLÄUFIG: Dreibuchstaben-Kürzel aus `charstat.sct` (`tricode_names_pp`), Dialogname einer Figur, Heldenkürzel |
| `engine/game/game_api_impl.*` | Skriptfunktionen 74, 75, 92, 101 (Feld 13), 109, 110, 171, 219, 223, 264, 268, 269, 295; `set_input_system` während eines Dialogs |
| `engine/game/command.h` | neue Befehle `Talk`, `DialogNext`, `DialogAnswer`, `DialogHeroes`, `DialogClose` |
| `engine/game/input.*` | `Hover::Kind::Talk`, `talk_actor_at` (Figur unter der Maus), Klick schickt `Talk` |
| `engine/game/sinks.h` | `AudioSink::play_speech`; `DialogSink` meldet Beginn, Zeile, BREAK, Ende |
| `engine/game/game_session.*` | `dialog()`, `can_talk`, `set_companions`, `input_system`; Befehle während eines Dialogs gesperrt; `state_hash` mit Dialogzustand |
| `app/game_dialog.h/.cpp` | `GameDialogView`: zeigt die aktuelle Zeile mit `ui::DialogPanel`, Gefährtenwahl, bei Händlern nichts, macht aus Eingaben Befehle |
| `app/game_view.cpp` | eingehängt: Dialog vor HUD und Welt, Mund-Zeiger, Sprache über `AudioDevice` |

Die Logik bleibt ohne Fenster und deterministisch: die Darstellung schickt nur Befehle, die Sprechdauer rechnet die Logik aus dem WAV-Kopf (nicht aus der Wiedergabe). Koop später: der Gastgeber schickt `DialogNext` usw., alle sehen denselben Zustand.

## Skriptseite: wie Dialoge starten und Ergebnisse zurückkommen

Aufrufe in allen Raumskripten (belegt, Test `dialog_script_events`): 75 `start_dialog` 406, 110 `load_next_dialog` 283, 269 `load_dialog_by_number` 284, 264 (silver-sct `func_108`) 78, 268 (`func_10c`) 144.

| Nr | Name | Umsetzung | Beleg |
|---|---|---|---|
| 75 | `start_dialog(ereignis, auslöser)` | startet das Ereignis aus der ENG des Raums, sonst aus `global.eng`; Namen ohne Groß-/Kleinschreibung, Leerzeichen am Rand zählen nicht (`boneyrd3` schreibt `" NULL"`) | 617 verschiedene Paare mit festen Zeichenketten stehen in den ENG und lassen sich starten, 22 fehlen (siehe unten), 34 haben eine Variable als Auslöser |
| 109 | `func_6d()` | Nummer des letzten `BREAKn` im laufenden Dialog, 0 nach dem Start | davhouse fragt nacheinander `== 1`, `2`, `3`, `4`, später `13`, `14`; boilintr `== 1` nach dem einzigen BREAK1 |
| 223 | `resume_conversation()` | setzt einen an `BREAKn` angehaltenen Dialog fort | boilintr: nach BREAK1 spielt der Hauswart `jangive`, gibt den Schlüssel, dann 223 |
| 74 | `func_4a()` | Antwort auf die letzte Frage: 1 ja, 0 nein, -1 noch keine | 12 Fundstellen, alle `switch(74)` mit `case 1`/`case 0` oder `== 0`, ausgewertet nach einer Frage mit `?` (dockside, cld_rd_3, h_camptp, rayalley, tavern01, h_orout, exbarrac) |
| 219 | `func_db()` | Antwort zurücksetzen | 20 Fundstellen, alle direkt nach der Auswertung von 74 |
| 264 | `func_108(auslöser)` | Auslöser aller Klickdialoge des Raums | dockside setzt `"ACT_3"`/`"ACT_4"`, die Kapitänsereignisse heißen `DVDCAP:ACT_3`, `DVDCAP:ACT_4` |
| 268 | `func_10c(figur, auslöser)` | Auslöser einer Figur, 0 = wieder der des Raums | burntedg nach dem Gespräch `func_10c(NMAYOR, "act2")`, kein Ereignis hat `act2`: er spricht nicht mehr; Chronist `func_10c(fade_chronicler, 0)`, gespielt wird `DVDCHR:NULL` |
| 269 | `load_dialog_by_number(ereignis, auslöser, n)` | Thema `n` für das Ereignis merken (startet nichts) | Chronist: `CHRONE` bis `CHRFOUR`, Nummer aus `chronicler_variation`; danach wartet das Skript auf den Klick (295) |
| 110 | `load_next_dialog(ereignis, auslöser)` | nächstes Thema, Rückgabe seine Nummer, am letzten bleibt es stehen | Chronist speichert die Rückgabe in `chronicler_variation`; die Themenliste endet mit `CHRTWO` doppelt (vermutet: Endlosschleife auf "Erzählt mir von Euren Taten") |
| 295 | `func_127(figur)` | wurde die Figur angeklickt (Spielvariable `clicked_character`)? | 81 Fundstellen; die Skripte setzen `clicked_character = 0` danach selbst (burntedg "clicked on char") |
| 101 | `func_65(figur, 13)` | 17, solange die Figur Partner eines laufenden Klickdialogs ist | vermutet: alle 13 Fundstellen mit Feld 13 vergleichen mit 17 und leiten die Auswertung eines Klickdialogs ein (rayalley "talking to villager"); andere Felder bleiben bei der NullApi |
| 171 | `func_ab(abstand, lage)` | ein Held der Gruppe höchstens so weit (waagrecht) von der Lage | vermutet: burntedg `func_ab(1400, &position)`, danach "in radius" und der Bürgermeister spricht die Gruppe an; 35 Fundstellen, immer Abstand und Lage |
| 92 | `func_5c(figur)` | Einmal-Animation der Figur fertig | vermutet: folgt in den Skripten auf `play_char_anim` (boilintr `jangive`, dockside William) |

Eingabesystem (273/118): Belegt ist, dass Skripte nach einem Dialog auf `get_input_sys() != 4` warten (297 Aufrufe von 118, viele davon so; boilintr, burntedg, tavern01). Umsetzung: beim Start wird es 4 (vorheriger Wert gemerkt), an einem `BREAKn` wieder der vorherige Wert, bei 223 wieder 4, am Ende der vorherige Wert. Ruft ein Skript während eines laufenden Dialogs `set_input_system`, gilt der Wert erst danach (eigene Wahl; tavern01 setzt an einem BREAK 2 und ruft dann 223, das passt dazu).

### Takt während eines Dialogs

Belegt, dass Skript 1 weiterläuft: an einem `BREAKn` muss das Skript den Stand sehen und 223 rufen (boilintr Fall 1 und 2, tavern01 Fall 2 bis 7), sonst stünde jeder Dialog mit BREAK für immer. Ob das Spiel zwischen zwei BREAKs anhält, ist offen; die Engine lässt alles weiterlaufen (Skripte, Figuren, Raumanimationen), sperrt aber die Spielereingabe (Gehen, Laufen, Ausgänge, Aktionen, Ansprechen), solange das Eingabesystem 4 ist. Die frühere Vermutung in `docs/module-vm.md` ("die Engine hält das Spiel an") ist damit für die Skripte widerlegt.

### Fehlende Ereignisse

22 Paare aus festen Zeichenketten fehlen in der ENG ihres Raums und in `global.eng` (Test): Chronist-Ereignisse `DVDCHR`, `SEKCHR`, `VIVCHR`, `JUGCHR`, `CAGCHR`, `CHICHR` in gno/gnosnake, haven/h_campbt, verdante/barrlink (je 6) und `CHICHR` in gno/screen1, dazu `S_DVDCAG`, `S_DVDCHI`, `S_DVDJUG` in verdante/gorge. Die Engine startet dann nichts und protokolliert es; das Eingabesystem bleibt, Skripte, die auf `!= 4` warten, laufen weiter. Stand Karte 3296: In gnosnake, screen1 und h_campbt steht der Chronist nicht im Raum (kein `nchronicl` unter den Figuren), die Zeilen sind dort totes Skript; in barrlink steht er, seine Zeilen fehlen in den Spieldaten selbst (das Original liest dieselben Dateien), er sagt dort also nichts. Das blockiert den Spielablauf nicht. Was das Original tut, ist offen (`global.eng` hat ein Ereignis `CHRONICLER`, vielleicht der Ersatz).

### Missing event in the Russian release (GitHub issue 2)

The Russian GOG release has no `DVDWIT:NULL` in `gno/entrance.eng` (27 events, English and German 28; compared on 2026-12-20). The professor's scene on the main story path starts it with 75 and waits for `BREAK1` with 109 while the input is locked. The exe looks events up by exact name and trigger (`0x49df10`) and 109 returns 0 without a dialog (`0x49e980`), so the original should stop there too (read from the disassembly, not observed). re-silver deviates: after a script asked for a dialog that is not there, the next 109 answers 1 once, the scene goes on without the lines. Other events the Russian release lacks (`h_camptp` `STATE1`/`STATE2`, `*CHR:NULL`) are click dialogs or optional. Test: `dialog_missing_event_releases_script`; the whole game runs through with the Russian data (autopilot, seed 1).

## Chronist

Die Raumskripte legen ihn mit `create_enemy(178)` an, Kennung "nchronicl". Belegt an der Exe (`0x48a4e0`): die Vorsilbe der Kennung ordnet die Figur ein, `n` ist eine Nebenfigur, auch aus `create_enemy`; er lässt sich also ansprechen. Vorher galt er der Engine als Gegner und schwieg.

Ablauf (47 Räume, gleich gebaut): das Skript fragt `get_char_handle_id(control_char_p)` und wählt mit 269 das Thema `chronicler_variation` des Ereignisses `DVDCHR`, `SEKCHR` usw.; der Klick spielt es, `open_save_screen` (302) öffnet das Speichermenü, ohne Speichern holt 110 das nächste Thema. Test `dialog_chronicler` (gno/liblink): drei Gespräche, CHRONE, CHRTWO, CHRTHREE.

Speichern beim Chronisten (Karte 3477). Belegt an der Exe (GOG 1.23):

- 302 (`0x4eaaa0`) merkt sein Argument (`0x7f0730`) und setzt den Zustand der Hauptschleife (`0x6bcbac`) auf 8. Dieser Zustand öffnet ein Menü (`0x4ea700`); vermutet die Speichern-Seite, denn nur der Speicherschreiber liest das gemerkte Argument.
- Der Speicherschreiber (`0x500df0`) setzt für die Dauer des Schreibens den `room_state` des laufenden Raums (`[0x7f2b14] + 8`, derselbe Satz wie die Türmerker) auf dieses Argument und danach zurück. Danach zählt er `saved_games_count` (`0x7f084c`, Eintrag 81 der Tabelle der Spielvariablen `0x6cad40`, die der Ausdrucksleser `0x4cf130` mit der Nummer aus dem Skript indiziert).
- Argumente der 49 Aufrufe (silver-sct `out/*.tsct`, nur gelesen): 41 mal 20, 6 mal 2, 2 mal 4. palace/nether ruft 302 beim Betreten in Zustand 1 vor dem Endkampf und lässt als 2 speichern; Zustand 2 startet beim Betreten denselben Auftritt ohne 302, nimmt David davor aber Magie und Waffen und gibt ihm zwei Gegenstände `nemshld`. haven/h_campbt hat für 20 beim Betreten einen eigenen Zweig. Vermutet daraus: das Original betritt den Raum beim Laden neu mit diesem Zustand.
- Das Verschwinden steht im Raumskript: hat sich `saved_games_count` geändert, ruft es 285, blendet den Chronisten aus (246, `char_gen` 8) und entfernt ihn 100 Takte später, sonst bleibt er und bekommt das nächste Thema.

Engine: 302 hinterlegt nur den Wunsch (`Story::take_save_request`), die Spielschleife öffnet die Seite (auch bei `save_anywhere=nein`; mit `-autopilot` verfällt der Wunsch). Gespeichert wird über `save_to_slot`, das den Zähler schon vor der Aufnahme erhöht, damit der Chronist auch im geladenen Stand geht. Eigene Abweichung: das Argument von 302 bleibt unbenutzt, weil unsere Stände den laufenden Zustand samt Skriptdaten halten; ein anderer `room_state` ließe dort das Skript eines Zustands laufen, dessen Figuren nie angelegt wurden. Tests `savegame_chronicler`, `shell_transitions`.

Offen: 285 (`0x4a3010`) bedient die Engine nicht. Belegt an der Exe: es geht über die Gruppe, löscht bei gesetztem Merker 8 (`+0x18`) diesen und legt den Effekt "electrocute fx" an, danach setzt es bei jedem Helden einige Felder zurück (`0x4f7930`). Vermutet: darunter eine Stärke, die neu aus Grundwert und Stufe berechnet wird. Welche Wirkungen im Spiel das sind, ist unbekannt.

## Rebellenlager

`engine/game/camp.h/.cpp`. Belegt an der Exe: die Bestätigung der Gefährtenwahl (`0x4a0950`, Fall `+`) merkt die Abgewählten in Wort 5 der Heldenliste und macht sie zu Nebenfiguren; Funktion 258 (`0x4cdc30`) schickt sie los: mit -1 an ihren Platz im Lager, sonst durch den genannten Ausgang, dabei speichert die Exe sie in den Raum haven/h_camptp an ihrem Platz (`0x4cbc90`). Die Plätze stehen in `valid_hero_list_p` (Wörter 1 bis 4: x, y, z, Richtung; David hat keinen).

Aufrufer von 258 (alle Räume mit `+`-Dialog): verdante/vivhouse und rain/tavern01 mit 0, verdante/undermil mit 1, monarea/location mit 3, haven/h_camptp Skripte 55 bis 59 mit -1 (Gespräch mit einem Wartenden).

Die Engine merkt die Wartenden bei der Handlung in derselben Liste wie die für das Finale zurückgestellten Gefährten (`Story::keep_char`, Spielstand ab Version 10) und stellt sie beim Betreten an ihre Plätze, außer das Raumskript legt sie selbst an (Zustand 1: nsekune). Wer wieder gewählt wird, verlässt das Lager. Test `dialog_companions_return_to_camp`.

## Klick auf eine Figur

Handbuch S. 15: über einer Figur wird der Mauszeiger zum Mund (`mouse.spr` Bild 9), Linksklick spricht sie an.

- Ereignisname (belegt): Kürzel des sprechenden Helden plus Kürzel der Figur, `DVDMAY` = David spricht den Bürgermeister (MAYOR) an. Von den 834 Ereignissen, die kein Skript nennt, bestehen 677 aus zwei Kürzeln der Liste in `charstat.sct`, bei allen 677 ist das erste ein Heldenkürzel (DVD 187, SEK 107, VIV 103, JUG 94, CAG 84, CHI 83; Python-Zählung, Test `dialog_script_events`). Die übrigen 157 sind Oberflächentexte in `global.eng`, Kampfrufe, Ereignisse mit Vorsilbe (`B_HERNO`) und Ähnliches.
- Kürzel (belegt): `charstat.sct` Skript 0 setzt `tricode_names_pp` auf Zeigerpaare (Kürzel, Name), 130 Einträge (Test `dialog_codes`: DAVID DVD, MAYOR MAY, JANITOR JAN, CHRONICL CHR, OLDVILL VOM, BOATMAN BOM ...). Die Namen haben Reste hinter dem Namen ("MAYORri", "CHRONICLpts"); ein Name passt, wenn er Anfang des Eintrags ist und kein Großbuchstabe folgt (eigene Regel, deckt alle geprüften Fälle). Der Name einer Figur kommt aus ihrer create_char-Kennung wie der Modellordner (`NMAYOR` → MAYOR).
- Auslöser: der der Figur (268), sonst der des Raums (264), sonst `NULL`. Belegt für die Hälfte: von 128 festen Auslösern aus 264/268 sind 58 Auslöser eines Ereignisses der Raum-ENG, 59 kommen in keiner ENG vor ("ARSE", "bug1205", "act2" beim Bürgermeister): vermutet ein absichtlicher Wert, der das Gespräch sperrt. 11 stehen nur in anderen ENG (meist `ACT2` gegen `ACT_2` geschrieben; offen, ob das Original solche Schreibweisen gleichsetzt).
- Ablauf: steht der Held weiter als 260 Einheiten weg, geht er erst hin (eigene Wahl), dann drehen sich beide zueinander, `clicked_character` wird die Figur, der Dialog startet. Dass der Held sich zuwendet, ist indirekt belegt (burntedg dreht bei Klickdialogen nur die übrigen Helden per Skript, beim Skriptdialog auch den Sprecher); dass die Figur sich zuwendet, ist vermutet. Beginnt unterwegs ein Skriptdialog (burntedg: nach 120 Takten im Umkreis spricht der Bürgermeister zuerst), bleibt der Held stehen.
- Mund-Zeiger nur, wenn es zum Helden, zur Figur und zum Auslöser ein Ereignis gibt (eigene Wahl); Helden der eigenen Gruppe und Gegner spricht man nicht an (Figuren mit Vorsilbe n sind keine, siehe Chronist). Trefferfläche: Rechteck um Füße und Kopf im Bild (Höhe 220 Einheiten).

## Andere Namen (265)

Belegt an der Exe (`silver.exe 0x4ca4a0`): Funktion 265 gibt einer Figur einen anderen Namen und, wenn der Eintrag eins nennt, ein anderes Porträt. Kasten (`0x4d9a40`) und Einblendung oben rechts (`0x504a00`) zeichnen beides von der Figur. Die Einträge stehen als Paare (Name, Bild in `bigports.spr`) in `char_override_names_pp`, gesetzt in `charstat.sct`: 0 Edith, 1 George, 2 Flo mit Bild 40, 3 Longjohn; Bild -1 lässt das Porträt stehen. Die Nummer -1 nimmt den Namen weg.

- Aufrufe: Albert heißt in verdante/dockside George, die alte Frau Flo, der Kapitän in rain/outertav Longjohn, die vier Dorfbewohner in verdante/subarch haben keinen Namen. Edith wird nie benutzt.
- Engine: `DialogRunner::set_name_override` merkt die Nummer je Figur (Spielstand ab Version 25), `game::speaker_look` gibt Name und Porträt an das Dialogfenster. Es endet mit dem Raum: im Original steht es in der Figur, und die Räume legen diese Nebenfiguren neu an.
- Eigene Wahl: eine Nummer außerhalb der Liste ändert nichts, das Original prüft sie nicht.

## Ablauf eines Dialogs

Phasen (`DialogPhase`): Zeile, Pause (BREAK), Frage, Gefährtenwahl, Händler.

- Zeile: Text, Sprecher, Farbe wie im Dialogfenster. Mit Text steht der Kasten neben der sprechenden Figur (`game::find_speaker` sucht sie nach Name und Ziffer wie `silver.exe 0x49e410`, `game::speaker_anchor` rechnet sie ins Fenster um; Maße in [module-oberflaeche.md](module-oberflaeche.md), Abschnitt Dialoge). Sprache: `speech_file(ordner, antwort)` im Ordner der ENG (Raum oder `global/global`), `AudioSink::play_speech`. Dauer aus dem WAV-Kopf in Takten (`WaveInfo`, aufgerundet; `dvdanyth.wav` 68 Takte).
- Weiterschalten: am Ende der Sprache plus 6 Takte Pause (eigene Wahl), ohne Sprache nur per Klick oder Leertaste (Handbuch S. 15, S. 14). Ein Klick schaltet die Seite weiter, auf der letzten Seite die Zeile (beendet die Sprache). Seiten einer gesprochenen Zeile folgen im Verhältnis zur Sprechdauer (Darstellung, eigene Wahl). Ob das Original von selbst weiterschaltet, ist offen; die Optionen kennen "nur Text", "nur Sprache", "Sprache und Text" (`global.eng` COM_TEXT, COM_SPE, COM_D&S), `set_auto_advance(false)` ist für "nur Text" vorbereitet.
- `BREAKn` (BREAK1 bis BREAK18; BREAK1 in 128 Themen, Themen je Name gezählt): Pause, siehe oben.
- `INTERUPT` und `INTERUP2` (56 und 8 Themen, je Name gezählt): vor ihnen endet die Zeile ohne Pause. Vermutet: der nächste Sprecher fällt ins Wort; 55 der 64 Zeilen davor enden mit "..." (Bürgermeister: "Entschuldigt bitte, könntet ihr..." INTERUPT "Wie könnt ihr es wagen"). `INTERUP2` steht beim Bürgermeister als zweite Unterbrechung im selben Thema; ob die Ziffer mehr bedeutet, ist offen.
- `?` (Frage, Ja/Nein): nach der Zeile Haken und Kreuz; die Antwort geht an Funktion 74. Belegt an rayalley (Test `dialog_question`): DVDVOM endet mit `?VOMBUY`, ja → das Skript startet `O_HERMON` ("Ich weiß, das ist 'ne Menge Geld", weil das Gold, Funktion 134, noch 0 ist), nein → `O_HERNO`. Fast immer ist `?` die letzte Zeile eines Themas.
- `+` (Gefährtenwahl): Porträts der Helden im Raum außer David (Handbuch: "The portraits of those heroes present are displayed"), Klick wählt ab oder an (rotes Kreuz), Haken bestätigt; David und höchstens zwei. Gewählte Figuren werden Helden und folgen, abgewählte bleiben als Figuren im Raum (Handbuch: "they will usually return to the Rebel camp", siehe Rebellenlager). Porträts aus `c_ports.spr` nach Ansicht gewählt (vermutet: 0 Cagen, 1 Chiaro, 2 David, 3 Vivienne, 4 Jug, 5 Sekune; eine Zuordnung `ui::hero_portrait` für Dialog und Leiste, Test `ui_hero_portrait`, Karte 3296).
- `$` (Händler): kein Dialogfenster, stattdessen das Handelsfenster (`docs/module-gegenstaende.md`, Händler); Haken kauft, Kreuz oder Esc geht ohne Kauf, dann läuft der Dialog weiter (Handbuch S. 16).

## Gruppe ohne Grenze (`unlimited_party`)

Eigener Zusatz, Vorgabe aus: `unlimited_party=yes` in `silver.ini`, Zeile "Unlimited party" im internen Menü (F10, Reiter Game) und im Launcher. Im Original-Modus gilt immer drei. Ohne Grenze nimmt jede Stelle, an der sonst bei drei Schluss ist, alle auf: Gefährtenwahl, Skripte, die Helden anlegen, Rückkehr in einen Raum, `-hero`. Die Geschichte hat sechs Helden. Ein Spielstand mit mehr als drei lädt auch ohne die Einstellung.

- Die Raumskripte sind für drei geschrieben: 93 zählen die Gruppe mit `get_next_char_from_list` auf und legen sie in Felder mit drei Plätzen. Sie bekommen deshalb immer höchstens David und zwei Gefährten. Ohne das blieb die Thronsaalszene nach `chains/cells` stehen (Durchspiel-Lauf), weil der vierte Held die Variablen des Skripts überschrieb.
- Bei mehr als drei fallen Gefallene aus dieser Aufzählung: `outro/e_cori_1` schickte sonst einen Toten los und wartete ewig auf ihn. Mit höchstens drei bleibt alles wie zuvor.
- Die übrigen Helden gehören zur Gruppe (folgen, kämpfen, wechseln den Raum), Zwischenszenen führen sie aber nicht: sie stehen dort, wo sie waren.
- Es gibt keine Ausweichregel: die Figuren folgen mit `110 + 50 * Platz` Abstand und stehen oft ineinander, in engen Räumen ragt die Kette aus dem Bild.
- Beleg: Test `game_party_unlimited`; der Durchspiel-Lauf (`playthrough`, alle Startwerte) kam am 22.12.2026 mit vorübergehend auf 99 gesetzter Vorgabe bis in den Abspann. Er läuft nicht dauerhaft so.

Startet ein Skript einen Dialog, während einer läuft, endet der alte (eigene Wahl, protokolliert). Raumwechsel beendet jeden Dialog.

## Test (`tests/test_dialog.cpp`)

| Fall | Inhalt |
|---|---|
| `dialog_codes` | 130 Kürzel aus charstat.sct, Zuordnungen, Dialogname aus der Kennung |
| `dialog_script_events` | alle Raumskripte mit eigenem C++ durchsucht: 617 Ereignisse gefunden und gestartet, genau 22 fehlen, 677 Klickereignisse aus Held plus Figur, Auslöser aus 264/268 |
| `dialog_boilintr` | gno/boilintr act1: Skript startet S_DVDJAN nach 102 Takten, Eingabesystem 2 → 4 → 2, erste Zeile DVDANYTH mit `levels/gno/boilintr/dvdanyth.wav`, Gehen gesperrt, ohne Klick bis BREAK1, Skript ruft 223 nach `jangive`, Ende, 10 Sprachdateien, danach geht David durch Ausgang 0 nach gno/boilarea; mit Klicks dieselbe Folge |
| `dialog_click_mayor` | verdante/burntedg: Klick auf NMAYOR (Ereignis DVDMAY:NULL), David geht hin; der Bürgermeister spricht zuerst (S_DVDMAY), BREAK1 und 223 durch das Skript, danach Auslöser act2, kein Gespräch mehr |
| `dialog_question` | rain/rayalley: Klick auf noldvill, Frage ?VOMBUY, 74 = -1, ja und nein, Skript startet O_HERMON bzw. O_HERNO |
| `dialog_input` | ClassicInput: Mund-Zeiger über dem Bürgermeister, Klick wird `Command::Talk` |
| `dialog_override_names` | subarch ohne Namen, dockside George und Flo (Bild 40), outertav Longjohn; Speichern und Laden, Stand der Version 24, Ende mit dem Raum |
| `dialog_choose_and_trade` | vivhouse S_VIVJOI: Gefährtenwahl ab- und wieder anwählen; h_orout B_SELECT:ALL: Händler verlassen |
| `dialog_companions_return_to_camp` | Sekune in vivhouse abgewählt, geht durch Ausgang 0, wartet in haven/h_camptp an ihrem Platz, kommt wieder gewählt mit |

## Bildbelege

Im Bilderordner der Karte (BMP und PNG), Entwicklungsrechner, 640 x 480, mit `-input` erzeugt, `-mute`:

| Datei | Inhalt |
|---|---|
| `dialog-hauswart-1`, `-2`, `-3`, `-break` | `-game gno/boilintr`: Skript startet das Gespräch; David (blaue Schrift, Porträt) "Hallo...?", Hauswart (rot) "Verschwinde, fremde Kreatur", bis "Ihr wart nett zu dem alten Hauswart ... ist ein Schlüssel." vor BREAK1 |
| `dialog-mund-zeiger` | `-game rain/rayalley`: Mauszeiger über dem Dorfbewohner wird zum Mund |
| `dialog-klick-dorfbewohner` | nach dem Klick: David ist hingegangen, Gespräch DVDVOM läuft |
| `dialog-frage-janein` | Frage ?VOMBUY mit Haken und Kreuz |
| `dialog-frage-antwort-ja` | nach Klick auf den Haken: das Skript startet O_HERMON ("Ich weiß, das ist 'ne Menge Geld ...") |
| `dialog-buergermeister-1`, `-2`, `-3` | `-game verdante/burntedg`: Mund über dem Bürgermeister, Klick, David geht los, der Bürgermeister spricht zuerst (S_DVDMAY, graue Schrift), David bleibt stehen |

## Belegt, vermutet, offen

Belegt: Ereignisname der Klickdialoge aus zwei Kürzeln (677 von 677 mit Held vorn); Kürzelliste in charstat.sct; 617 Skriptereignisse in den ENG, 22 fehlen; BREAKn hält an und 223 setzt fort (sonst liefen boilintr und burntedg nicht durch, beide im Test); Skripte laufen während eines Dialogs; Eingabesystem 4 während des Dialogs; Antwort einer Frage über 74 mit 1/0 und Rücksetzen über 219 (Fundstellen); Sprachdatei je Antwort; boilintr- und rayalley-Abläufe im Test.

Vermutet: Bedeutung von 101 (Feld 13 = 17 im Gespräch), 171 (Gruppe im Umkreis), 92 (Animation fertig), 264/268 als Auslöser von Raum und Figur, 0 bei 268 = Raum; Auslöser ohne Ereignis sperren das Gespräch; INTERUPT als Unterbrechung; die Figur dreht sich zum Helden; Porträts der Gefährtenwahl.

Offen: ob das Original zwischen BREAKs das Spiel anhält; ob es am Ende der Sprache selbst weiterschaltet und wie lange die Pause ist; Ziffer in INTERUP2; was bei fehlenden Ereignissen geschieht (CHRONICLER in global.eng?); `ACT2` gegen `ACT_2`; Hingehen vor dem Gespräch (Abstand); Händler mit Waren (Gegenstände fehlen); Bedeutung von Eingabesystem 1 und 2.

## Schnittstelle

```cpp
#include "game/dialog_runner.h"

const DialogRunner& d = session.dialog();
d.phase();            // None, Line, Break, Question, ChooseHeroes, Trade
d.line();             // aktuelle Antwort (ui::DialogStep: Name, Sprecher, Farbe, Text, Vorzeichen) oder nullptr
d.speech_path();      // "levels/gno/boilintr/dvdanyth.wav", leer ohne Sprache
d.speech_ticks();     // Dauer in Takten; d.line_start() Takt des Beginns
d.serial();           // ändert sich bei jedem Wechsel von Zeile oder Phase
d.hero_candidates();  // Gefährtenwahl
session.can_talk(handle);                      // Mund-Zeiger
session.submit(Command::talk(handle));         // ansprechen
session.submit(Command::simple(Command::Kind::DialogNext));
session.submit(Command::dialog_answer(true));
session.submit(Command::dialog_heroes({sekune}));
session.submit(Command::simple(Command::Kind::DialogClose));
```

`AudioSink::play_speech(handle, path)` spielt, `stop_sound(handle)` beendet; `DialogSink` meldet `dialog_started`, `dialog_line`, `dialog_break`, `dialog_ended`. Darstellung: `app/game_dialog.h` (`GameDialogView::update` vor HUD und Welt, `draw` nach dem HUD).

Beim Zusammenführen nachzutragen (nicht hier geändert, um Konflikte zu vermeiden): `docs/module-spiel.md` Tabelle "Skriptfunktionen", Zeile Platzhalter (Dialog 75 ist jetzt umgesetzt, Verweis hierher) und "Nächste Schritte" 2; `docs/module-vm.md` "Offen: ob Dialoge die Skripte anhalten" (beantwortet: nein, siehe oben); `docs/xp-build.md` Meilenstein 5 "Dialog mit einem Bewohner" (erreicht).
