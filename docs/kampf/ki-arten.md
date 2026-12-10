# Kampf: einzelne KI-Arten

Ausgelagert aus `docs/module-kampf.md`.

## Springende Gegner, Art 14 (Karte 3583)

Betrachter (`fbeholdp`), die Flayer, `ffuge`, `fdedqueen` und `fsilver` haben die KI-Art 14 (`chartemp.sct`). Umsetzung `engine/game/combat_teleport.cpp`. Sie ersetzt die eigene KI nicht: die Figur kämpft wie sonst und springt dazwischen.

Belegt an der Exe (GOG 1.23, KI-Funktion `0x469ea0`):

- 262 `set_char_state_param` (`0x4522f0`) schreibt Feld, Wert in den Block eines Moduls. Modul 2, Feld 1 ist die Liste der Sprungplätze, Feld 3 ihre Anzahl. Ohne Liste bleibt die Funktion im Wartezustand 1.
- **Silver springt nicht über diese Funktion**: `palace/s_throne` setzt für ihn keine Liste. Seine Sprünge macht Skript 19 des Raums selbst (209, 246, 267).
- Werte aus der Vorlage (`0x452470`): 6 Abstand, 7 Wahrscheinlichkeit in Prozent, 9 Pause zwischen zwei Prüfungen, 11 = 1 mit Animation. Flayer: 1000, 50 %, 50 Takte; `ffuge` 1000, 40 %, 2000; `fdedqueen` 1000, 40 %, 300.
- Erste Prüfung 60 Takte nach dem ersten Ziel. Ist es näher als der Abstand oder fliegt ein Geschoss auf die Figur zu (`0x489a90`, höchstens 10 Grad daneben), springt sie mit der Wahrscheinlichkeit, wenn sie das Ziel vor sich hat (`0x451c70`, Skalarprodukt über 0,707), sonst dreht sie sich erst hin.
- Sprung: übrige Module aus, Merker `0x8800000` (bei `0x800000` kehrt die Schadensfunktion `0x4bb3a0` sofort zurück: unverwundbar), Animation 142, versetzt, Animation 141. Platz ist der, dessen nächster Held am weitesten weg ist (`0x46a550`). Die nächste Prüfung folgt 80 Takte später.

Abweichungen: die Exe zählt jede Pause einen Takt länger, hier springt die Figur je einen Takt früher; in Zwischenszene und Dialog wird nicht gesprungen (eigene Wahl wie bei der übrigen KI).

Vermutet oder vereinfacht: der Abstand ist der zwischen den Figuren im Raum; die Liste `0x7f0510` sind die Helden (erschlossen); nur Geschosse der Helden zählen; die Exe wartet auch auf das Ende ihres Effekts (Länge nicht ermittelt), hier zählt die Animation, ohne Animation (Betrachter) 20 Takte je Hälfte. Offen: die Effekte der Felder 4 und 5; ob die Menschenanimationen an allen diesen Figuren richtig aussehen (nicht am Bild geprüft).

Spielstand: Kampfzustand 9 (Plätze und Zustand), ältere Stände bleiben lesbar. Test `combat_teleporting_flayer` (`palace/s_room_1`).

## Rend, Art 18 (Karte 3583)

`lmetalon/blacjohn` legt `frend` (chartemp 121) an, ohne Skriptfreigabe. Umsetzung `engine/game/combat_rend.cpp`, die Zustandsnummern sind die der Exe (101 mit Feld 2 liefert sie).

Belegt an der Exe (GOG 1.23, KI-Funktion `0x464c90`):

- Auftritt: Masken setzen, Eingabesystem 2, 240 Takte warten, nach (-4946, -436, -883) gehen (`0x6b8850`), Eingabesystem 1, Animation 129, 360 Takte warten.
- Masken: Blitz (0x8008) heilt, alles andere zählt 0,22. Betäubt: alles außer 0x8008 mal 1,81, nichts gedämpft.
- Wahl: Ziel nicht vor ihm: drehen. Bis 1000 Nahkampf, bis er wieder weiter weg ist. Bis 2200 bei einem Wurf von 1 aus 0 bis 2 spucken, sonst Ansturm. Weiter weg spucken, ohne Vorrat näher gehen.
- Spucken: Animation 104, bei Bild 29 Geschossart 16 (Blitz, Tempo 30, Satz 6 in `damage.sct`). Drei Spucker, 300 Takte später entweder drei Mondminen oder (bei mehr als drei Minen im Raum) wieder drei Spucker, dann abwechselnd.
- Ansturm: Animation 103, dabei dreht er ein Grad je Takt, unter halbem Leben bricht er sie bei Bild 90 ab. Ist die Strecke in Körperbreite frei (`0x466040`): Animation 101, dann 102, alle 10 Takte 1/16 schneller bis zur Höchstzahl. Sonst geht er zu einem der acht Plätze `0x6b8860`, von dem aus ein Held frei zu sehen ist.
- Wer ihm im Weg steht (`0x4662b0`), wird umgerissen und nimmt 100, je eigener Stufe um ein Fünftel gewachsen, davon 80 % fest plus bis 40 % gewürfelt.
- Gegen den Rand: Höchsttempo + 1/4 (bis 2), Animation 64, dann Animation 19 für 90 mal Höchsttempo Takte (112, 135, 157, 180). Ein Treffer, der ihn zucken lässt, beendet das früher.
- Er zuckt nur betäubt, und nur auf Hiebe mit Code unter 20 (Drehhiebe, nicht der schnelle Hieb) oder Geschosse und Zauber.
- Mondminen (chartemp 212): der Spucker erzeugt sie, wo er den Boden trifft, 300 um den Helden (`0x4b2db0`, `0x4739b0`). Sie schweben mit (1 - Rends Leben) mal 26 plus 10 je Takt auf ihr Ziel zu (`0x4667a0`, `0x462a10`). Stirbt eine, explodiert sie (`0x47b310`): Fläche mit `damage.sct` Satz 44 (Effekt `area_earth` 5).

Vermutet, vereinfacht oder eigene Regel: im Nahkampf kämpft er mit der KI der Engine; "Boden frei" und "gegen den Rand" prüft die Engine mit ihrem eigenen Boden; das Tempo des Ansturms ist der Weg der Animation 102 je Bild; er dreht sich ohne Animation; Abschuss auf zwei Dritteln der Körperhöhe; der Spucker fliegt wie die Feuerbälle der Engine; die Mine erscheint nach der Flugzeit und bleibt 60 vor dem Helden stehen; ihre Fläche trifft nur die Gruppe, sofort und mit dem größeren Radius des Satzes; alle Würfe aus dem Generator der Engine.

Offen: wann eine Mine von selbst zündet (gelesen ist nur die Explosion beim Tod, kein Auslöser bei Berührung); der Rückweg, wenn er auf eine andere Höhe gerät (Zustand 0x13); der erzwungene Spucker nach 120 Takten Zucken (hier unerreichbar, weil er außerhalb der Betäubung nicht zuckt); Erschütterungen, Staub, Sterne über dem Betäubten und die Töne.

Spielstand: Kampfzustand 10, ältere Stände bleiben lesbar. Test `combat_rend`.

## Eisdrache, Art 11 (Karte 3583)

Der Auftritt steht in `docs/kampf/bosse.md`. Der Kampf danach: `engine/game/combat_drake.cpp`, Zustandsnummern der Exe.

Belegt an der Exe (GOG 1.23, `0x4589c0`):

- Masken: immun gegen alles außer 0x40001 (Feuer), dieses Übrige zählt 0,22, Eis heilt.
- Im Auftritt vereisen die Gefährten (Takt 70 und 90 des letzten Abschnitts, `0x48cf20`): sie handeln nicht, nehmen keinen Schaden und bleiben so, bis er tot ist.
- Schleife: drei verfolgende Eisgeschosse (Animation 82, Bild 43, 74, 105, Geschossart 19, Satz 3), Sprühatem (Animation 14 mit halbem Tempo, 25 Geschosse der Art 20, Satz 4), dann 600 Takte offen: Klingen wirken, nichts ist gedämpft. Flug mit drei Geschossen, Landung, offen für Feuer (1,81), ein großes Geschoss (Art 21, Satz 5), zweiter Flug, 150 Takte Pause, von vorn.
- Ein Treffer, auch ein wirkungsloser, schließt das offene Fenster; nach dem ersten bleiben noch 90 Takte.
- Ist David nach den Geschossen oder dem Fenster näher als 1200, hebt der Drache ab und lässt nach 50, dann alle 200 Takte Eis zwischen beiden niedergehen (Fläche, Satz 20), bis David wieder weg ist.
- Satz 20 hat Merker 8: er vereist, wenn die Gruppe mehr als einen Helden hat (`0x4bb3a0`).

Vermutet, vereinfacht oder eigene Regel: Flüge sind nur Animationen und Stehbilder, er bleibt an seinem Platz (in der Exe trägt der Animationsweg die Figur, die Engine bewegt Figuren nicht mit); Drehen ohne Animation; Abschuss auf zwei Dritteln der Körperhöhe; der Sprühatem läuft mit vollem Animationstempo, die Abschusstakte sind die der Exe; die Fläche trifft nur die Heldenliste; der geführte Held vereist 150 Takte.

Nicht gebaut: die Reaktionen der Helden im Auftritt, der Eisregen beim Brüllen (Effekt `area_ice` 0, Satz 68 ohne Schaden), die Fläche des großen Geschosses (Satz 5, 30), die Kugel `borb` (Gegenstand 83), die beim Treffer im Fenster herabfällt, Sterne und Töne. Offen: die Figur 0xc60000, die der Drache statt David angreift, wenn sie im Raum ist.

Durchspiel-Route 16_palast: ein Feuerzauber, weil Klingen nur im Fenster wirken und das Fenster nur bei Abstand kommt. Spielstand: Kampfzustand 11. Test `combat_ice_dragon`.

## fplguebos, Art 12 (Karte 3583)

haven/pathend legt ihn mit 151 an (Typ 83) und gibt ihm mit 262 an das Verhaltensmodul 2 drei Wellenprogramme (Felder 0 bis 2) und 31 Sprungplätze (Felder 5 und 6). Umsetzung `engine/game/combat_plague.cpp`, Test `combat_plague_boss`.

Belegt an der Exe (KI-Funktion `0x4644d0`, Modul 3 = `0x466eb0`) und an den Raumdaten:

- Jede Welle ist ein Feindgenerator (2, dann 3, dann 4 `fplguemen`), die Figur spielt dazu Animation 91. Modul 3 ruht erst, wenn alle Männer erschienen und tot sind (`0x4c67d0`, Zustand 5).
- Kommt ihm ein Held näher als 850 oder fliegt ein Geschoss auf ihn zu, ruft er die nächste Welle, wenn Modul 3 ruht; sonst springt er: Animation 26, 80 Takte unverwundbar, dann steht er auf dem Platz, dessen nächster Held am weitesten weg ist (`0x464b50`), um 180 Grad gedreht.
- Blitz zählt bei ihm 0,22, er zuckt nur auf Drehhiebe.

Nicht belegt oder anders: Nach der dritten Welle kämpft er mit der KI der Engine. Das Skript legt ihn auf y = 1420 an, der Boden liegt bei -62; er wird beim Start auf den Boden gestellt (Annahme: im Original fällt er).

Nicht gebaut: Animationstempo (75000/65536 zu Beginn, nach einem Sprung Lebensanteil mal 1,2 plus 0,2) und der Sprung, wenn er länger als 160 Takte im Trefferzustand hängt.

Folge für das Spielen: Die Wanderer des Raums belegen Gegnerplätze (höchstens acht). Solange die nächste Welle keinen Platz hat, springt er nur. Die Route `25_grabung` erschlägt deshalb drei Golems und wirft einen Feuerzauber auf die Männer.

## fsamnimp, Art 13 (Karte 3583)

gno/screen2 legt vier Golems und den Schamanen (Typ 135) an und gibt ihm mit 262 (Modul 3, Feld 1) ein Generatorprogramm: bis zu 16 weitere Golems, einer, sobald weniger als fünf Gegner im Raum sind. Umsetzung `engine/game/combat_shaman.cpp`, Test `combat_shaman`.

Belegt an der Exe und an den Daten:

- Nur der Golem kann liegen bleiben (`chars/golem/golem.sct`: Merker `0x1000000` in object_p + 32, Grenze 4 in character_stats_p + 164). Solange ein Schamane lebt, stirbt er nicht (`0x47e420`): Leben = Höchstwert durch 2 je Tod, er liegt unverwundbar. Der vierte Tod ist endgültig. Er steht auf, wenn der Schamane ihn belebt oder stirbt (`0x480450`, Animation 113).
- Der Schamane (`0x4668d0`) ist unsichtbar und greift nicht an. Kommt ein Held näher als 500, geht er auf 1200 Abstand. Alle 100 Takte sucht er den nächsten liegenden Golem, geht hin, zeigt sich, wartet 100 Takte, spielt Animation 96 und belebt ihn bei Takt 22; danach ist er wieder unsichtbar. Sichtbar kann man ihn schlagen.
- Gibt es keinen Golem mehr, zeigt er sich und kämpft.

Vermutet oder anders: Der Generator läuft nach seinem Tod weiter (er ist in der Exe eine eigene Aufgabe, ein Anhalten beim Tod wurde nicht gefunden). Unsichtbar ist hier wie bei 170 (nicht gezeichnet, nicht anwählbar). Der Ort beim Ausweichen ist eine eigene Wahl aus zwölf Richtungen; nach dem letzten Golem kämpft er mit der KI der Engine.

Nicht gebaut: die Effekte beim Erscheinen und Beleben, Animation 91 des Schamanen bei neuen Golems, und die Generatoren der Schamanen vom Typ 106 (gno/libarea2, 4, 5; sie haben keine KI-Art 13).

Folge für den Durchspiel-Lauf: gno/screen2 dauert mit den 16 Golems deutlich länger. `06_keller` wartet vor dem ersten Raum 300 Takte, damit es bei einer Heilung bleibt; das verschiebt nur den Würfel.

## Rattengott und Tarasque, Art 8 (Karte 3583)

`fratgod` (rain/ratunder) und `ftarasqu` (verdante/swamp3), Funktion `0x4697c0`, in der Exe `ai_tarra`. Umsetzung `engine/game/combat_tarra.cpp`, Tests `combat_ratgod` und `combat_tarasque`. Die Zahlen stehen in `chartemp.sct`: Anlauf 4 bzw. 100 Takte, Nahkampf 500, Pause 200, Schwäche Satz 16 bzw. 2.

Belegt an der Exe:

- Auftritt (Animation 128), dann Nahkampf mit der eigenen KI: immun gegen die Sätze 0xff, Sätze 0xff00 zählen 0,22.
- Danach abwechselnd: geladener Zauber (Animation 57; solange schwach gegen seinen Satz und immun gegen alle anderen; ein Treffer, der ihn zucken lässt, bricht ab), dann Pause; schwerer Hieb (Animation 58, Angriffscode 16 mit doppelter Stärke).
- Nur der Rattengott zaubert sofort, wenn er im Nahkampf mehr als 7 Prozent seines Lebens verliert.
- Beim Zaubern, in der Pause danach und beim Hieb zuckt er nicht (Merker 0x8000000).

Vermutet oder anders: Der Zauber ist der Flächenzauber seiner Kugel aus `chartemp.sct` in der Stufe von dort (`0x471ea0` mit dem Gegenstand in Platz 2). Das Zucken bricht über die Trefferphase der Engine ab.

Nicht gebaut: die Ladeeffekte und Töne, der Zusatz im Trefferbild des schweren Hiebs (`0x48aa30`) und der Gegenstand 83, den die Tarasque bei jedem zweiten abgebrochenen Zauber fallen lässt.

## ffirel, Art 10 (Karte 3583)

verdante/arena legt ihn mit 151 an (Typ 0), wartet mit 101 auf Zustand 1 und schickt dann mit 262 an Modul 2: fünf Feuerlöcher (Felder 0, 1), Startloch (2), zwölf Wurfplätze (13, 14) und den Gegnertyp der Feuergeister (11, Wert 1). Umsetzung `engine/game/combat_firel.cpp`, Test `combat_fire_boss`.

Belegt an der Exe (`0x45a460`) und an den Daten:

- Masken: Satz 2 trifft 1,81 mal, Feuer und Fäuste gar nicht, die Sätze 0x330000 zählen 0,22 (darunter die Schwerter der Gruppe).
- Er steht in einem Loch. Ist ein Held näher als 600, taucht er ab (Animation 58, unverwundbar und unsichtbar), 180 und noch einmal 180 Takte später kommt er wieder (Animation 57). Sonst schießt er alle 180 Takte zweimal (Takt 13 und 20 der Animation 59, Geschossart 10: Satz 0, Feuer, Tempo 25), ohne zu zucken.
- Unter 75, 50 und 25 Prozent Leben wirft er 1, 2 oder 3 Feuergeister: ein Feuerball auf einen Wurfplatz setzt beim Aufschlag einen ab (`0x45b0a0`, Merker `0x200000`). Sind alle da, taucht er ab, bis kein anderer Gegner mehr lebt.
- Mehr als 120 Takte im Trefferzustand: er schießt sofort.

Vermutet oder anders: Er wählt das Loch einmal zu Beginn (das nächste beim Helden, `0x45b2b0`). Die Exe wählt neu, wenn er den Helden aus den Augen verliert; das ist nicht gebaut. Steht der Held so, dass kein Wurfplatz passt, nimmt er den nächsten bei sich (die Exe sucht weiter).

Nicht gebaut: die Feuerlöcher als Effekte, Töne, und der Gegenstand 83, den jeder Geist mitbekommt.

Folge für den Durchspiel-Lauf: `15_sumpf` stellt David weiter als 600 vom Loch und wirft Eiszauber; vor der Truhe in verdante/swamp3 wartet der Lauf auf das Ende des Kampfs.

## fyimpboss, Art 3 (Karte 3815)

gno/libarea5 legt ihn mit `create_enemy(119, 0, ...)` bei (-603, -997, -4344) an (Skript 17, danach `start_boss_fight` 259, in der Engine ohne Wirkung) und lässt dann die Bezerker-Imps (Skript 22) und Davids Gefährten kämpfen. Umsetzung `engine/game/combat_impboss.cpp`, Zustandsnummern der Exe, eine Funktion je Zustand (`ImpBossStep`). Tests `combat_impboss_data`, `_near`, `_smash`, `_spit`, `_save`.

Belegt an der Exe (GOG 1.23, KI-Funktion `0x4570e0`, Sprungtabelle `0x457848`, Byte-Tabelle `0x457890`; die Funktion endet vor `0x457970`, das ist der Feuerdämon) und an den Daten:

- Zustand im KI-Block + 0x1ac, Zähler + 0x1b4 und + 0x1b8. Die Tabelle belegt 0 bis 12, 20, 21, 22 und 31; 13 bis 19 und 23 bis 30 tun nichts, 0xffff löscht nur zwei Merkwörter (`0x7f36c8`, `0x7f36cc`, vermutet Bildschirmzittern, siehe unten). Ohne Ziel (`+0x9e4`) geht jeder Zustand außer 0 und 1 in 12 und wartet.
- 0 (`0x457195`): Merker `0x800` und `0x8000000` an der Figur, weiter nach 1, dann 2. Nichts in der Funktion löscht sie: `0x800` überspringt die allgemeine Wahrnehmung der Figur (`0x482...`: dort wird bei gesetztem Bit der Wahrnehmungsteil ausgelassen), `0x8000000` ist der Merker "zuckt nicht". Treffer lassen ihn nie zucken und wecken nicht die KI der Engine.
- 2 (`0x4571eb`): Abstand in der Abstandstabelle der Figur (`[Figur+0x7c]+0x12c + 28 * Index des Ziels`, dieselbe Tabelle wie in `0x483aa0`) kleiner als 3 mal die Summe der Körperradien (`character_stats_p + 52`, bei ihm 120): Zähler 25, Zustand 9. Sonst, wenn der Pfad zum Ziel fehlt (`0x4b4650`, Pfadsuche `0x4b6ce0`): Zustand 20. Sonst `0x4b1f60(Figur, Ziel, 490.0)`: sucht auf einem Ring (490 mal 2,0, also 980 um das Ziel, ab der Seite des Bosses, in Schritten zu 30 Grad) einen Punkt mit Sichtstrahl und geht hin: Erfolg Zustand 3 mit Zähler 200, Misserfolg Zähler 25 und Zustand 9. Danach in jedem Fall: steht das Ziel um mehr als 20 höher (`[0x6ab0a0]`, 20,0), geht er zu ihm (`0x457920`), setzt `+0x1b8` auf 45 und wechselt nach 21.
- 3, 4: der Weg (Zustand 3 wechselt nach 20, wenn der Weg abreißt, nach 21 wie oben, nach 4, sobald er angekommen ist; 4 nach 5, sobald er steht). In beiden zählt `0x4578b0` den Zähler herunter und ruft nach 200 Takten 2.
- 5: zum Ziel gehen (`0x457920`: Zielpunkt in `[Figur+0x7c]`, Gehauftrag `0x47f570`), nach 6.
- 6: ist er angekommen (`0x4578f0`: Figurzustand 8 und `[Figur+0x7c]+0x28` gleich 0, setzt Figurzustand 13), `+0x1b8` gleich 35. Steht er (Figur + 0x14 gleich 13), zählt `+0x1b8` herunter; bei 0 beginnt der Hieb 28 auf das Ziel (`0x497520`), Stimme 1, Zustand 7.
- 7: steht er wieder, ohne dass das Wirkbild erreicht war: Zähler 25, Zustand 9. Sonst beim Bild 24 (Wort 6 des Angriffssatzes): Effekt `misc` 5 (Befehl 4, Satz 48 in `damage.sct`, Element Erde, Grundwert Fläche 10, Wörter 5 und 6: 160 und 650) an `[Figur+0x7c]+0x84`, Stimme 2, die beiden Merkwörter auf 1, Zustand 8.
- 8: steht er, spielt er Animation 122 (`pfew`), die Maske `character_stats_p + 116` (mal 1,81) bekommt 0x280100 (Klingen, Fäuste und 0x100), Zähler 150, Zustand 9.
- 9: Zähler herunter; bei 0 die Maske wieder ohne 0x280100, Hieb 29 (Ausfall, Platz 10 der Figur: `yimpstmp`) auf das Ziel, Zustand 10.
- 10: wie 7 (steht er früher: Zähler 25, Zustand 9), beim Bild 24 Effekt `misc` 5 am Knoten 34 (gelesen aus `[Modell + 0x88] + 0xac`: Knoten 34 mal 4, Lage im Knoten), Stimme 2, Zustand 11. 11: steht er, nach 2.
- 20: ist er zum Stehen gekommen, geht er zum Ziel (`0x457920`), `+0x1b8` gleich 45, Zustand 21. 21: nach der Ankunft Blickmodus auf das Ziel (`[Figur+0x70]+0x6c` gleich 2, `+0x68` das Ziel); steht er und ist `+0x1b8` herunter, beginnt die Spuck-Animation (Platz 91, `0x47efa0`), Zustand 22. 22: im Bild 28 (das Bild, das er in diesem Takt überschreitet, `[0x6ab0a4]`, 28,0) eine Spucke der Geschossart 0 (`0x475eb0`, Tabelle `0x6b9698`: Tempo 40, Satz 45 in `damage.sct`, Element Säure, Grundwert Geschoss 20) vom Knoten 6 auf das Ziel; steht er, nach 2.
- 31 (`0x457813`): geht zum Platz (-263, -998, -4437) (`0x6b8418`, `0x4b17d0`), und wenn er dort steht, nach 2. Gewählt wird er vor dem Sprung in die Tabelle, wenn eine Prüfung auf dem Boden unter ihm (`0x4b4920` auf `[[Figur+0x7c]+0x44]+0x28`) anschlägt.
- Daten (`chars/yimpboss/yimpboss.sct`, `chartemp.sct`): Typ 119 `grow_big_yellow_imp`, Figurnummer 1703936, 60 Lebenspunkte, Stufe 2, Radius 120, Höhe 300, immun gegen 0x10000 (Schleuder). Eigene Angriffe: Platz 0 und 1 `yimpsmsh`, Platz 10 `yimpstmp`, je Knoten 19 und Trefferfenster 15 bis 24. Die Angriffscodes 28 und 29 wählen Platz 0 bis 5 bzw. 10 und 11 (`0x48deb0`). Animationsplätze 91 `yimpspit`, 122 `pfew`, 38 `diedrop`. Die KI-Art steht in `chartemp.sct` als `3 2 -1`, dazu Modul 0 mit Wert 2 und Paar (3, 360). In der Funktion selbst steht kein Zufallsaufruf.
- Wahrnehmung (`0x468620`): für `0x4570e0` gilt derselbe Weg wie für die übrigen Gegner (ein Ziel, das nicht mehr in der Wahrnehmungsliste steht, `0x468e50`, wird verworfen, dann Wahl nach dem Modus in `KI+0x16c`); nur der Feuerdämon `0x457970` hat dort einen Zweig ohne die Prüfung.

Vermutet, vereinfacht oder eigene Regel:

- Das Ziel ist der nächste lebende Held der Heldenliste, bis er stirbt (die Exe wählt über das Verhaltensmodul 0 mit Wert 2; der Radius 360 aus dem Paar ist nicht geprüft).
- "Steht" (Figurzustand 13) ist hier: kein Gehauftrag, keine Animation, kein Kampfzug. "Angekommen" ist das Ende des Gehauftrags der Engine (`approach` bis 80 Prozent der Reichweite, wie die allgemeine KI), nicht der Zähler `[Figur+0x7c]+0x28`. Der Ring ersetzt den Sichtstrahl durch einen vorhandenen Weg. Dass beim Abreißen des Wegs (Zustand 3, Bedingung `[Pfad+0] == 0` und `[Pfad+4] == 4`) nach 20 gewechselt wird, ist nicht gebaut.
- Die Hiebe 28 und 29 laufen über die Nahkampfregeln der Engine (Trefferfenster, Waffe, Reichweite); die Erdwelle kommt als Fläche dazu: ein Rechteck vor ihm, Halbbreite 160, Länge 650 (Wörter 5 und 6 des Satzes, Deutung wie beim Schlag von dragade offen), nur auf die Heldenliste, ihre Streuung würfelt der Kampf. Sie liegt hier am Boss statt an `[Figur+0x7c]+0x84` bzw. Knoten 34 (die Engine hat keine Knotenlagen).
- Die Spucke fliegt gerade auf Davids Brust aus zwei Dritteln der Körperhöhe statt vom Knoten 6, Säure mit dem Bild der Säurekugel; der Flächenanteil des Satzes (50, Radius 300) fehlt wie bei der Kugel von dragade.
- Beim Hieb wirkt die Exe-Tabelle `0x48e680` vermutlich mit einem Zufall unter den Varianten (Platz 0 bis 5); hier gilt immer Platz 0.

Nicht gebaut: Zustand 31 (Auslöser nicht gelesen, ohne ihn bliebe der Code unerreichbar), die beiden Merkwörter `0x7f36c8` und `0x7f36cc` (gesetzt vom Wirkbild des Hiebs bis zum Stehen, vermutet Zittern des Bildes), die Stimmen 1 und 2 (`0x502b60`), der Blickmodus-Eintrag `[Figur+0x70]+0x6c` (die Engine dreht ihn zum Helden), `0x6b8418` und der Todesablauf (die Engine spielt `diedrop` wie bei anderen Gegnern).

Spielstand: Kampffassung 18 (Zustand, Zähler, Ziel, letztes Bild, Gehen), ältere Stände bleiben lesbar. Kein Raum der Durchspiel-Routen legt ihn an, der Durchspiel-Lauf bleibt im selben Takt.

## Weitere KI-Arten (Karte 3583)

Alle Endgegner-KIs der Tabelle `0x6b6e50`, die ein Raum der Spieldaten anlegt, sind nachgebaut (Art 3 fyimpboss, 8, 10, 11, 12, 13, 14, 16, 18, 19). Alles andere kämpft mit der eigenen KI der Engine.

Angriffslust (`ai_level`): `chartemp.sct` führt je Gegnertyp die KI-Art, bei einer Art einen Wert und Paare bis -1, dann Verhaltensmodule [Nummer, Wert, Paare, -1] bis -1 (Exe `0x451900`). Die Stufe ist der Wert von Modul 7. Vorher las die Engine das erste Paar mit Schlüssel 7 und bekam bei Art 14 die Sprungwahrscheinlichkeit (40, 50, 100) und bei `fplguebos` 75. Test `gamedata_enemies`.
