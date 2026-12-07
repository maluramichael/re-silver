# Lösungsweg: vom neuen Spiel bis zum Abspann

Stand 07.12.2026, GOG-Fassung 1.23 deutsch. Grundlage für den Durchspiel-Test (`docs/durchspielen.md`). Alle Schritte fährt der Test inzwischen (außer dem unnötigen Schritt 25); Berichtigungen daraus stehen bei den Schritten, die Belege in den Klammern sind die alten.

## Belege und Quellen

Hinter jedem Schritt steht, worauf er sich stützt:

- **[Lauf]** die Routen 01 bis 34 fahren das heute (Stand im Worktree `agent-af7d385b3ad6d3fd4`).
- **[Skript]** an den `.sct` gelesen, Ausgänge und Schlösser an den Raumarchiven und `chars/door_key.sct` (eigener Leser nach `engine/world`). Wege ohne Prüfung, ob sie innerhalb des Raums begehbar sind.
- **[alt]** die Routen 14 bis 25 sind das vor der Türregel gefahren.
- **[Lösung]** nur aus einer Komplettlösung.

Komplettlösungen (nur zum Abgleich der Reihenfolge, nichts übernommen):

- https://www.kerstins-spieleloesungen.de/loesungen/silver.htm (deutsch)
- https://www.mogelpower.de/cheats/loesung.php?id=17823 (deutsch)
- https://rpggamers.com/walkthrough/silver-2 (englisch, früher the-spoiler.com)

Eine englische Lösung spricht bei Thadeus von einem U-Boot. In den Skripten ist es ein Floß mit Fährmann (`nraft`, `nboatman`).

## Früher offene Stellen

- **rain/wizard:** `free`, `zone 18`, Thronsaal, Teleport nach spires/entrance. Zu Fuß geht es erst nach dem Ventil (Schritt 21). [Lauf]
- **Keller:** Auslöser ist die Figur `nfatbob` im Lager auf Zustand 6: beim Verlassen schreibt `haven/h_camptp` Skript 2 das Raumgedächtnis, das `rain/tavern01` Skript 9 abfragt. [Lauf]
- **Glocke in rain/ray_sec:** jedes Geschoss durch die Fläche der Art 18 setzt `global_collision_type` (Exe 0x492930, 0x4952e0). Der Lauf nimmt den Feuerzauber (dass die Exe Zauber wie Geschosse prüft, ist vermutet); eine Fernwaffe hat David an dieser Stelle nicht. Der Rebell in barroom gibt die Schriftrolle Falke (28), die dafür nicht gebraucht wird. Dieselbe Regel sollte für die Brücke in chains/wozroom gelten (nicht gefahren). [Lauf, Exe]

## Weg in Spielreihenfolge

### Anfang bis Thadeus (fährt der Lauf)

1. **verdante/dockside, davhouse, davinner.** Vorspiel, Schwert 16 und Schild 48 aus der Truhe, Übungen mit dem Großvater, Fuges Überfall. Weiter: davhouse Zustand 3. [Lauf]
2. **Dorf, barrlink, haven/havenadd, h_torain, h_cavext, h_campbt.** An den Soldaten vorbei ins Rebellenlager. Weiter: havenadd schickt nach h_torain, die Szene in h_campbt (Zustand 1) nach h_camptp. [Lauf]
3. **haven/h_camptp, h_cavext, gno/entouter, entrance.** Fackel 89 holen und anlegen. Weiter: mit Fackel ist die Höhle passierbar. [Lauf]
4. **gno/gnostair, courtyrd, gotolift, goingdwn, boilarea, boilintr, screen1 bis screen6.** Silberschlüssel 57 vom Hauswart (öffnet screen3 Ausgang 1), Feuerdämon in screen6. Weiter: screen6 setzt gnolib1 3 und baut boilarea um. [Lauf]
5. **gno/teleroom, haven/h_camptp, rain/rain_loc.** boilarea Zustand 3 führt zur Sternwarte (teleroom 2): Klickfläche 18, Film BOAT2, h_camptp 2, Gespräch mit dem Herzog, rain_loc 1. [Lauf]
6. **rain/wiztower, haven/h_campbt, h_orout, h_oracle.** Turm des Othmar. Weiter: wiztower setzt h_campbt 3, von dort zum Orakel: Zauberhorn 99 und Karte (107). [Lauf]
7. **winter/icecave1, 2, 4, ice_tomb.** Endgegner fangus, **Kugel Eis (1)**. Weiter: icecave4 setzt h_camptp 4 und gno/entrance 4. [Lauf]
8. **rain/wiztower, wizenter, inwiztow.** Horn 99 öffnet wiztower Ausgang 0, Othias, **Kugel Feuer (0)**. Schlüssel 58 ist wertlos (winter/inturt fehlt). [Lauf]
9. **gno/entrance (Zustand 4).** Professor (`nprof_vel`) ansprechen. Weiter: beim Verlassen setzt Skript 17 cld_rd_3 auf 3 und h_camptp auf 15 (nur einmal, danach Zustand 5). [Lauf, Skript]
10. **verdante/burntedg, rain/tavern01, towngate, cld_rd_3.** Schlüssel 59 vom Bürgermeister (tunlpas Ausgang 1; t_square Ausgang 0 ist tot, Merker 4), Dublone 101 vom Kapitän (30 Gold), Glockencode vom Alten, Jug mitnehmen, Glocke 3-2-1. Weiter: der Fährmann prüft Gegenstand 101; die erste Fahrt geht nach wizard Zustand 1. [Lauf]

### Schloss, Türme, Sumpf, Winterpalast

11. **rain/wizard.** Antwort 1 (setzt h_camptp 5), dann Klickfläche 18 (siehe oben). [Lauf bis zum Gespräch, Rest Skript]
12. **palace/s_throne.** Zwischenszene, Teleport nach spires/entrance. [Skript, Test]
13. **spires.** entrance, spires02, la_corri, dann (a) la_madel, **window**: Jag, Drache, **Kugel Leben (2)**, Raumgedächtnis 12345; (b) la_derel, **steproom**: Kämpfe, Truhe mit Amulett 69. Beides Pflicht. [Skript, alt]
14. **verdante/firetree, swamp6, swamp2, swamp3.** Amulett 69 öffnet firetree Ausgang 1 (der Klick schließt nur auf, dann läuft die Szene mit dem Baum; erst der nächste führt durch); Endkampf, Schlüssel 60. [Skript, alt]
15. **winter/cliffsa (Schloss 60) bis palace33, palace34.** Weg ab h_campbt über turt, snow, pass, bridges, statues. Eisdrache in palace33 (Raumgedächtnis 12345), in palace34 **Kugel Erde (4)** und Schlüssel 70. [Skript, alt]
16. **Kloster (jederzeit nach 14).** monarea/location ist eine Brücke auf zwei Ebenen: die Höhle erreicht man über loctomon, monleft, monastry, moninner und minleft. monkcave: Mönch ansprechen (gno/entrance 5), in Gno Kräuter 105 bei `nwhittle`, zurück zum Mönch, Rückblende gallery1/2, Schlüssel 61 von Reuben. Dann verdante/outermil (Schloss 61), undermil, mill1: **Kugel Blitz (3)**. [Skript, alt]

### Keller, Kanäle, Chains

17. **haven/h_camptp, Zustand 6.** Beim Betreten wird aus 5 eine 6, wenn Schritt 13a und 15 erledigt sind (Skript 0). Bens Gespräch abwarten, `nfatbob` ansprechen, Raum verlassen. [Skript]
18. **rain/tavern01, tavern02, barroom.** Mildew (`ntavman!`) ansprechen, er öffnet den Keller, der Held geht von selbst durch Ausgang 1; Szene mit William. [Skript]
19. **rain/ray_sec.** Glocke mit Fernwaffe treffen (siehe oben). In barroom zeigt ein Rebell auf Klick einen Spezialangriff, laut Lösungen "Falke". [Skript, Name Lösung]
20. **raythird, rayfive, adesew14, 10, 06, 01, 07, temple, ratunder.** In adesew01 das Ventil 98 mitnehmen. Tempelkampf, Rattengott, **Kugel Säure (5)**. [Skript, alt]
21. **rain/adesew02.** Erst alle Gegner, dann Klickfläche 18 (Rad) mit Ventil 98: Szene in palace/s_throne (Zustand 2), zurück. Setzt wizard 4 (rep1) und cld_rd_3 6 (rep1): Weg nach Chains offen. [Skript, alt]
22. **Nach Chains:** cld_rd_3 Ausgang 2, fld_kngt, r_bridge, bunks, rayround, raystair, rayjoin, jack2 (Ausgang 2, Schlüssel 70), jackjoin, jack3, chains/bridge. [Skript, alt]
23. **chains/hall, room2, wozroom, cells, arches, bigroom1, 5, 4, chain, bigroom7, mosslink.** In hall auf der unteren Ebene nach Osten gehen: ein Gegner läuft zur Winde und öffnet damit Ausgang 1. In cells über die Linie vor der Zelle gehen, die Schützen oben mit Zauber treffen, dann spricht der Herzog von selbst. Für Fuge braucht es einen Gefährten. In room3 liegen 100 Gold. Weiter: in arches Klickfläche 18 (Spülung, öffnet die Treppe); in chain **Fuge** (lässt Schlüssel 68 fallen); in mosslink Schlüssel 62. Zurück zu cells, Ausgang 1: Herzog frei, David landet in winter/palace33 (Zustand 3, setzt h_camptp 7), dockside 4 (rep3). [Skript, alt ohne Prüfung der Spülung]

### Deadgate, Grabung, Atro

24. **verdante/dockside, deadgate.** Kapitän, Überfahrt für **300 Gold** (Skript 20), mit Gefährten (sonst hängt boneyrd3). dockside rep3 hat auch einen Ausgang nach shipdock; ob er ohne Bezahlen begehbar ist, ist nicht geprüft. shipdock, jetty, telecave, boneyrd3 (Steinschlüssel 64), boneyrd2, boneyard: Gegner, dann Scruttock, Schriftrolle 102. boneyard Skript 10 setzt haven/pondend auf 3 (rep1). [Skript, alt]
25. **deadgate/pitprop (laut Lösung: John nennt William als Verräter).** Setzt h_camptp 8. Für den Fortgang nach den Skripten nicht nötig. [Skript, Inhalt Lösung]
26. **haven/glade, pondend (Ausgang 2), stairs1, fountain, orchard1, basdome, canyon2, dig.** **Kugel Zeit (6)**, Schlüssel 66. [Skript, alt]
27. **haven/basdome, path, pathend.** Gegnerwellen, Schlüssel 63 aufheben, Ausgang 1 öffnen, Truhe mit Knochenschlüssel 65. [Skript, alt]
28. **deadgate/boneyard Ausgang 1 (Schloss 65), atro/atro4, atro1, atro9, atro8, atro10.** Königin der Toten, **Kugel Licht (7)**. In atro10 über eines der Teleportfelder auf die obere Ebene. [Skript; Tor zur Königin im Test `game_doors_atro_queen`]

Nebenwege, laut Ausgängen nicht nötig: Truhe in spires/entrance mit Schlüssel 64 (Amulett 80), rain/adesew10 Ausgang 1 mit Schlüssel 66 (laut Lösung Armageddon), Goldschlüssel 56 aus chains/wozroom für die Bibliothek in Gno, chains/moss.

### Metalon, Silvers Palast, Abspann

29. **haven/h_camptp, Zustand 9.** Setzt jeder Kugelraum, sobald David alle 8 hat. Herzog (ACT_9), Gefährten wählen, `change_scene` nach lmetalon/met_beam. [Skript; Übergang im Test `story_probes`]
30. **lmetalon: metleft, boar, boar_two, lmiddle, kinghd_3.** In kinghd_3 alle Gegner besiegen, dann fällt Analekt 84 (Skript 7), aufheben; Ausgang 1 geht 120 Takte später auf. Klickfläche 18 ist nur der Schalter für das siedende Öl (Skript 6) und nicht nötig; solange das Öl läuft, wartet der Abwurf. [Skript]
31. **black_1, black_2, met_maze, met_maz2, met_maz3, black_2, black_3, black_in.** black_2 ist eine Brücke auf zwei Ebenen: nach black_3 geht es nur, wenn man von den Irrgängen her hineinkommt. Gegner besiegen, Klickfläche 18 mit Analekt, dann auf das geöffnete Feld (bei 1845, 2845, -4950): setzt black_3 auf 2 und bringt die Gruppe dorthin. [Skript]
32. **black_3 (Ausgang 3), boarbody, bloodfal.** Gegner besiegen, Klickfläche 18 mit Analekt (wird verbraucht, Waffen werden abgenommen und zurückgegeben): boarbody auf 2 (rep1), im Blutfall erscheint der Chronist. [Lauf]
33. **Zurück über boarbody zu black_3, auf das Teleportfeld** (bei -2602, 1560, -2358): nach bloodfal führt es nach blacjohn (davor zurück nach black_in). Dort Rend (`frend`), danach Stufenaufstieg und Chronist; Ausgang 1 nach palace/s_gates. [Lauf]
34. **palace: s_gates, s_cori_1, s_room_1, s_stway, s_cori_2, s_room_2.** In s_room_2 je eine Taste aus 18/19 und 20/21, erst dann sind die Ausgänge frei. Gefahren sind 18, dann 20 [Lauf]. Nach dem Skript gibt es keine falsche Taste: die zweite des Paars tauscht nur die Plätze der beiden Helden [Skript]. Es braucht zwei Helden. Nach der rechten Taste erscheinen zwei Gegner auf Simsen, nur Zauber treffen sie [Lauf].
35. **s_room_3, s_circle, s_link.** s_link Skript 5 setzt s_throne auf Zustand 3. Schlüssel 68 und 72 (s_boxrup, s_boxrlo) liegen nicht auf diesem Weg. [Lauf]
36. **palace/s_throne, nether.** Silver (Kugel `fsilv_orb`), Nemesis, Apocalypse. [Lauf, Test `story_final_battles`]
37. **outro: e_throne, e_link, e_circl2, e_room_2, e_cori_2, e_stway, e_cori_1, e_gates, e_onship.** OUT2.AVI, Gespräch, OUTCOMP.AVI, `end_game`, Abspann. [Lauf]

## Fallen für den Test

- h_camptp 9 wird von späteren Skripten überschrieben (7 nach Chains, 8 in pitprop). Die achte Kugel erst danach holen; mit Licht als letzter passt das. [Skript]
- Reihenfolge der Pflichtstücke: 13 (69), 14 (60), 15 (70), 17 bis 21 (cld_rd_3 rep1), 23 (dockside 4), 24 (102), 26/27 (65), 28.
- 300 Gold vor Schritt 24 sichern.
- Schritt 19 braucht Magiepunkte (oder eine Fernwaffe).

## Größte Unsicherheiten

- Gegnernamen und Inhalte mit [Lösung] sind nicht an den Daten geprüft.
- Die Tasten 19 und 21 in s_room_2 sind nicht gefahren.
