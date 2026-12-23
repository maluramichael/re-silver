# Kampf: Endkämpfe und Endgegner

Ausgelagert aus `docs/module-kampf.md`.

## Endkämpfe (Karte 3293)

Thronsaal (palace/s_throne Zustand 3), palace/nether und das Finale laufen allein über die Raumskripte bis `end_game`. Belegt im Test `story_final_battles`: David startet allein, schlägt zu, solange der Spieler führt, sonst greift der Test nicht ein. `story_boss_dragade` prüft den Auftritt in spires/window.

Belegt an der Exe (GOG 1.23):

- Die Gegner-KI ruht in Zwischenszene und Dialog (Eingabesystem 2 und 4): Abfrage `0x4983d0`, KI-Funktionen `0x45fe60` und `0x456e60`. Die beiden KI-Funktionen ruhen auch beim Eingabesystem 0; das ist hier nicht nachgebaut. Vorgegebene Angriffe (`char_attack`) laufen weiter (eigene Wahl). Ohne diese Pause erschlug die Kugel in s_throne David, während er per Skript an seinen Platz lief.
- Jeder Endgegner hat eine eigene KI-Funktion (Tabelle `0x6b6e50`, Index = erster Wert des KI-Teils in `chartemp.sct`: 16 dragade, 19 apocalypse). Die Skripte geben ihn mit `fn_2` frei und warten auf das Eingabesystem 1; diesen Wechsel macht die KI nach ihrem Auftritt (apocalypse `0x4556e0`: `resume_conversation`, warten bis kein Dialog läuft, `set_input_system(1)`; dragade `0x4533a0`). Umsetzung `game/combat_boss.cpp`.
- 109 `get_dialog_answer` (`0x49e980`) liefert ohne Dialog 0, vorher die letzte BREAK-Nummer (s_throne hing in den Schritten 7, 19 und 60).
- 138 und 299 (`0x49f0c0`, `0x4a2a50`, Prüfung `0x495290`) sind eine Schwelle aus zwei Punkten, kein Quader. Beide gelten in jedem Raum (138: 96 Aufrufe in 71 Skriptdateien). Belegt ist: die Tür-Szene in gno/boilarea hing an den fehlenden Laufgruppen (`docs/kampf/gruppen-autopilot.md`, Test `game_group_walk`). 139 (`0x49f1b0`): kein Held mehr unterwegs.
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
- Treffer: Animation 57 (`dblaugh`), dann zweimal 59 (`dbrapid`) mit je einem geraden Feuerball bei Bild 18 und 25 (Geschossart 10, Schadenssatz 0: Grundwert 24). Ein Treffer beim Lachen oder nach dem Rufen macht ihn 60 Takte wehrlos, danach eine Salve. Der Merker dafür (`+0x1c8`) gilt nur bis zum Ruhezustand 3, der ihn in jedem Takt löscht (`0x457c32`): danach lacht er wieder.
- Tempo der Feuerbälle 25 je Takt.
- Abwehr: ist ein Geschoss der Art 7 (Eisstab 73, Hammer 100) waagerecht weniger als 600 entfernt (`0x457b60`, Wert `0x6aa5e8`), spielt er Animation 106 (`dbdefend`), Figurenzustand 0x18, KI-Zustand 13. Nicht beim Lachen und nicht zwischen Rufen und dem Ende von 74, wohl aber aus der Wehrlosigkeit. In diesem Zustand nimmt er von vorn (80 Grad zu jeder Seite) keinen Schaden (`0x4bb3a0`), das Geschoss endet an ihm. Danach folgt eine Salve (`0x457d60`). Zurück wirft er es nicht: das verlangt den Merker 2 an Objekt + 0x18 (`0x474f40`), sein Skript setzt dort nur 0x800.

Vermutet oder eigene Regel: unverwundbar und unsichtbar bis zum Ende der 125 Takte (sichtbar ab 301, der Rasterer kennt keine Durchsicht); Treffer wirken auch während des Lachens; Lage der Hände 200 über und 80 neben ihm; die Werte des Dämons sind die aus `charstat.sct` (Stufe 3, WISDOM 9; ob die Exe sie beim Anlegen ändert, ist nicht geprüft), damit nimmt ein verfolgender Feuerball (Satz 46) 8 bis 10 und ein gerader (Satz 0) 4 Lebenspunkte; gerade Feuerbälle enden dort, wo David beim Abschuss stand; Aussehen von Portal und Geschossen (Feuerkugel der Magie).

Vereinfacht bei der Abwehr: er dreht sich sofort (Exe 12 Grad je Takt); aus der Wehrlosigkeit folgt die Salve gleich nach der Abwehr, ohne den Rest der 60 Takte; ein abgewehrter Schuss anderer Art bringt ihn nicht zum Lachen; Zauber treffen ihn auch in der Abwehr.

Nicht gebaut: die Stimmen und die Dauertöne.

Angriffsklick: schwebt das Ziel (der Boden darunter liegt mehr als 100 tiefer) und führt die gerade Linie zu keinem Platz in Reichweite, sucht `CombatSystem::approach` rundum den Platz mit dem kürzesten Weg (eigene Regel).

Tests `combat_fire_demon`, `combat_attack_around_basin`, `magic_items_demon_guard`, `magic_items_demon_tired`. Spielstand Version 16 (Kampfzustand 6, Magie 2). Bilder im Ordner der Karte (`daemon-*`).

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
