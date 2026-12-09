# Durchspiel-Lauf

Regel (07.12.2026): "Niemand darf schummeln, alles mit realen Mitteln, damit die komplette Logik getestet wird. RPGs kann man gern im God-Mode spielen." Heilen wäre erlaubt, wenn es markiert und gezählt wird, der Lauf braucht es nicht mehr (Abschnitt "Hilfen", Karte #3823). Alles andere (Wege, Rätsel, Schlüssel, Dialoge, Raumwechsel) läuft über Spielerbefehle. Kein Raumsprung, kein gesetztes Flag, kein geschenkter Gegenstand. Klickflächen (`zone`) gelten nur, wenn kein Dialog die Eingabe sperrt und die Fläche im Bild liegt; sonst läuft der Held erst hin.

Ein Test spielt das Spiel vom neuen Spiel an in Spielreihenfolge durch, nur mit Handlungen, die auch ein Spieler hat: laufen, Ausgang benutzen, ansprechen, Klickfläche, Gegenstand benutzen und ausrüsten, kämpfen, Dialog beantworten. Kein `debug_goto`, keine gesetzten Skriptvariablen. Karte #3297, Stand 07.12.2026.

## Aufruf

```
SILVER_BACKGROUND=1 .local/bin/silver_test.exe "C:/GOG Games/Silver" playthrough
SILVER_BACKGROUND=1 .local/bin/silver_test.exe "C:/GOG Games/Silver" playthrough_seeds
```

`playthrough_seeds` spielt den ganzen Lauf mit den Startwerten 1 bis 10 des Zufalls (Spielstände im Speicher, je rund 20 Sekunden, `SILVER_PLAY_SEEDS=<n>` für mehr) und verlangt für jeden den Abspann und null Hilfen. Wie alle Tests mit Spieldaten wird er ohne sie übersprungen.

- Routenfahrer `engine/game/playthrough.{h,cpp}`, Test `tests/test_playthrough.cpp`, Route je Abschnitt in `tests/playthrough/NN_name.route` (der Test liest sie zur Laufzeit, Änderungen an der Route brauchen für ihn keinen Neubau). Neue Befehle stehen in `Playthrough::command`, neue Abschnitte in `playthrough_sections`.
- Nach jedem Abschnitt liegt ein Spielstand in `.local/playthrough/NN_name.sav`, der Test lädt ihn gleich wieder. Das Protokoll der Engine steht in `.local/playthrough/playthrough.log`.
- `SILVER_PLAY_FROM=<abschnitt>` beginnt beim Spielstand davor, `SILVER_PLAY_TO=<abschnitt>` hört dort auf. `SILVER_PLAY_SEED=<n>` wählt den Startwert des Zufalls (Vorgabe 1) und legt die Spielstände in `.local/playthrough/seed<n>/` ab, damit sich die Läufe nicht überschreiben.
- Der Startwert (`GameSession::set_seed`, Schalter `-autopilot-seed <n>` bei `silver.exe -autopilot` und `-showcase`, im Launcher auf dem Reiter Developer "Random seed") gilt ab dem neuen Spiel für den Würfel des Kampfs (`CombatSystem::rng_`), den der Magie (`MagicSystem::rng_`), die Würfel der Gegnergeneratoren und die Wahl der Befehlslisten (`CharScripts::roll`). Der Vorgabewert 1 lässt alle bei ihren festen Anfangswerten (`seed_salt()` ist 0), sein Lauf ist also derselbe wie vor dem Schalter. Eine geladene Spielstand-Datei bringt ihre Würfelstände selbst mit.
- `load <abschnitt>` in einer Route macht beim Spielstand jenes Abschnitts weiter (Zweig), `cast <kugel> <figur>` zaubert auf alle passenden Figuren, `door <n>` klickt den Ausgang an; an einem Schloss wartet der Fahrer, bis der Held dort aufgeschlossen hat.
- Der Befehl `look` in der Route gibt Figuren, Ausgänge, Klickflächen, Rucksack und nicht umgesetzte Skriptfunktionen aus, bei einem Hänger passiert das von selbst.

## Zusehen (Schaufenster, Karte #3551)

```
.local/bin/silver.exe -data "C:/GOG Games/Silver" -showcase [-showcase-window x,y,b,h] [-showcase-speed n] [-showcase-sound] [-showcase-hold]
```

Dieselbe Route mit demselben Fahrer im Fenster (`app/showcase.cpp`, re-playbook Abschnitt 31, alle Spiele zusammen: `re-playbook/tools/showcase.ps1`). Oben rechts stehen Schritt n von allen und die Zahl der Hilfen, am Ende "fertig, Hilfen: n" für 10 Sekunden, dann schließt das Fenster selbst (mit `-showcase-hold` bleibt es, ein Abbruch bleibt immer stehen); Esc beendet.

- `-showcase-window` ist das Außenmaß in echten Pixeln. Das Fenster soll den Fokus nicht nehmen, nicht dauerhaft oben liegen, kein Vollbild kennen (Alt+Enter wirkt nicht) und die Maus nicht fangen. Eingaben ändern den Lauf nicht.
- Belegt am versteckten Fenster (`display_showcase_tile`): Außenmaß, kein `WS_EX_TOPMOST`, Alt+Enter und Mausfang wirkungslos. Nicht geprüft am sichtbaren Fenster: Fokus beim Erscheinen, Lage in der Fensterreihenfolge, Ton.
- `-showcase-speed 1` ist Echtzeit (30 Takte je Sekunde, der ganze Lauf rund drei Stunden). Jeder Takt wird gezeichnet, ein hohes Tempo begrenzt also die Zeichenzeit. Ton nur mit `-showcase-sound` und ab Tempo 2 immer stumm.
- silver.ini und die Spielstände des Spielers werden weder gelesen noch geschrieben, die Stände der Abschnitte bleiben im Speicher. Filme entfallen wie im Test.
- Die Routen stecken als Ressourcen in der Exe (`app/CMakeLists.txt`), laufen also auch aus dem Setup-Install. Nach einer Änderung an einer Route für das Schaufenster neu bauen.
- Prüfen ohne sichtbares Fenster: `SILVER_BACKGROUND=1` mit `-shot bild.bmp [-shot-tick n]`, `-quit-tick`, `-quit`; gezeichnet werden dann nur die aufgenommenen Bilder, der ganze Lauf dauert so unter zwei Minuten. Tests `display_showcase_tile` (Fensterlage) und `showcase_banner` (Einblendung).

## Stand

Der Lauf geht vom neuen Spiel in einer Linie bis zum Ende: `end_game` in outro/e_onship (je nach Startwert um Takt 340.000 bis 350.000), Abspann-Bildschirm, Hauptmenü (`ShellFlow`; den Bildschirm selbst prüft `credits_screen`, der Lauf zeigt ihn nicht). Er braucht rund 20 Sekunden. Alle Schritte 1 bis 37 des Lösungswegs (`docs/loesungsweg.md`) außer dem unnötigen Schritt 25.

| Abschnitt | Inhalt | endet in |
|---|---|---|
| 01_verdante | Vorspiel, Davids Haus, Übungskampf, Überfall durch Fuge | verdante/davhouse |
| 02_dorf | Dorf, Kaserne, Verfolger am Tor | haven/h_torain |
| 03_haven | Höhle, Rebellenlager, Herzog | haven/h_camptp |
| 04_gno | Fackel, Höhle, Grabkammer, Weg nach Gno | gno/entrance |
| 05_bibliothek | Treppe, Hof, Truhe unter der Veranda (Gold), Aufzug in den Keller | gno/boilarea |
| 06_keller | Silberschlüssel, Gewölbe, Feuerdämon, Professor und Herzog | gno/teleroom |
| 07_sternwarte | Sternwarte, Aufbruch aus dem Lager | rain/rain_loc |
| 08_rain | Stadt, Turm des Othmar, Orakel | haven/h_orout |
| 09_karte | Reise mit der Weltkarte ins Lager und nach Rain | rain/to_dock |
| 10_winter | Eishöhlen, fangus, Kugel des Eises | winter/ice_tomb |
| 11_othias | Turm des Othias, Kugel des Feuers | rain/inwiztow |
| 12_spruch | Spruch des Professors in Gno für den Fährmann, Gold aus der Bibliothek | gno/entouter |
| 13_faehre | Schlüssel 59, Dublone, Glockencode, Jug, Stadttor, Fähre zu Thadeus | rain/wizard |
| 14_spires | Schloss, Teleport zu den Türmen, Kugel des Lebens, Amulett 69 | spires/steproom |
| 15_sumpf | Feuerbaum, Sumpf, Schlüssel 60 | verdante/swamp3 |
| 16_palast | Winterpalast, Eisdrache, Kugel der Erde, Schlüssel 70 | winter/palace34 |
| 17_kloster | Kloster, Mönch, Kräuter in Gno, Rückblende, Schlüssel 61 | verdante/monkcave |
| 18_muehle | Mühle, Kugel des Blitzes | verdante/mill1 |
| 19_kanal | Fatbob im Lager, Tavernenkeller, Glocke mit dem Feuerzauber | rain/raythird |
| 20_tempel | Kanäle, Tempelkampf | rain/temple |
| 21_rattengott | Rattengott, Kugel der Säure | rain/ratunder |
| 22_ventil | Ventil, Wasser ablassen, Weg nach Chains | rain/wizard |
| 23_chains | Winde, Herzog, Spülung, Fuge, Schlüssel 62, Gold in room3 | winter/palace33 |
| 24_deadgate | Überfahrt (300 Gold), Scruttocks, Schriftrolle | deadgate/boneyard |
| 25_grabung | Ausgrabung, Kugel der Zeit, Schlüssel 65 | haven/pathend |
| 26_atro | Königin der Toten, Kugel des Lichts | atro/atro10 |
| 27_metalon | Herzog im Lager, Aufbruch nach Metalon | lmetalon/met_beam |
| 28_koenigshaupt | bis kinghd_3, Analekt | lmetalon/kinghd_3 |
| 29_schwarzturm | black_2 über die Irrgänge, Feld in black_in | lmetalon/black_3 |
| 30_blutfall | Eberkörper, Analekt im Blutfall | lmetalon/bloodfal |
| 31_schwarzjohn | Teleportfeld in black_3, Rend | lmetalon/blacjohn |
| 32_silberpalast | Silvers Palast, Tastenrätsel mit Zaubern auf die Simse | palace/s_room_2 |
| 33_thronsaal | s_room_3, s_circle, s_link, Auftritt im Thronsaal | palace/s_throne |
| 34_finale | Silver, Nemesis, Apocalypse, Weg durch outro, Abspann | outro/e_onship |

## Startwerte

Karten #3823 und #3842: der Lauf mit den Startwerten 1 bis 20 des Zufalls bis zum Abspann, null Hilfen. Der Test `playthrough_seeds` spielt 1 bis 10 (`SILVER_PLAY_SEEDS=20` bis 20), einzeln `SILVER_PLAY_SEED=<n>` mit dem Test `playthrough`. Takt am Ende, gemessen am 11.12.2026 an der GOG-Fassung 1.23 (Test `playthrough_seeds` mit `SILVER_PLAY_SEEDS=20`):

| Startwert | Takt am Ende | Hilfen |
|---|---|---|
| 1 (Vorgabe) | 347330 | 0 |
| 2 | 344846 | 0 |
| 3 | 345226 | 0 |
| 4 | 349522 | 0 |
| 5 | 350718 | 0 |
| 6 | 347510 | 0 |
| 7 | 345310 | 0 |
| 8 | 349332 | 0 |
| 9 | 345876 | 0 |
| 10 | 347758 | 0 |
| 11 | 345878 | 0 |
| 12 | 346226 | 0 |
| 13 | 347516 | 0 |
| 14 | 344718 | 0 |
| 15 | 343122 | 0 |
| 16 | 345426 | 0 |
| 17 | 344250 | 0 |
| 18 | 341874 | 0 |
| 19 | 347034 | 0 |
| 20 | 347242 | 0 |

Dazu liefen die Startwerte 21 bis 35 einzeln durch (alle grün, null Hilfen). Die Takte ändern sich mit jeder Änderung an Kampf, Magie, Generatoren, Autopilot oder Route (vor der Karte #3823: 353926 für den Vorgabewert). Ein Stand, der den Vorgabewert nicht ändert, ändert auch den Takt nicht (belegt: mit dem Schalter, aber Vorgabe 1 endete der Lauf wie vorher im Takt 353926, bevor die Kampftaktik und die Routen geändert wurden).

## Messungen (Karte #3823)

Vor der Karte, 10.12.2026, Startwerte 1 bis 5 mit der alten Taktik (nur Schlagen): 1 und 2 grün mit je einer Heilung (gno/screen2 und screen4), 3 und 4 fielen in 05_bibliothek (David geht mit 26 von 96 Lebenspunkten in den Hinterhalt der Imps in gno/entrance: die Soldaten in verdante/barabott und exbarrac nehmen ihm 50 bis 70 Punkte, bis zur Stufe nach dem Feuerdämon heilt nichts außer Essen), 5 in 25_grabung (`take 63`: die Pestgegner waren nicht besiegt). Der Vorgabewert 1 endete dabei im Takt 353926, wie vor dem Schalter.

Danach, nach Taktik, Truhen-Wiederholung, `eat` und den Routenänderungen (Startwert 1 bis 20, je ganzer Lauf, null Hilfen): 19 von 20 grün, Takte 342790 bis 351806. Rot ist Startwert 9: David stirbt in 06_keller am Feuerdämon (am Eingang von gno/screen6 69 von 96 Lebenspunkte). Dessen Feuerbälle gehen durch `take_damage`, Ausweichen und Schild helfen nicht (`docs/module-kampf.md`), und mehr als 96 Lebenspunkte hat David erst nach der Stufe, die das Skript nach dem Dämon setzt. Offen, der Lauf ist dort vom Würfel abhängig.

Wo die anderen Läufe fielen und was daran geändert wurde (alles belegt am Lauf, jeweils neu gemessen):

- 25_grabung: die Pestgegner in haven/path töteten bei den Startwerten 13 und 15 die Gruppe, solange nur der Blocker-Schlag gegen sie lief. Die Route zaubert dort jetzt Feuer (`cast 0 fplguemen`), danach waren die Teilläufe dieses Abschnitts aus den Ständen aller 16 Startwerte grün. Mit der Änderung fiel Startwert 5 einmal beim Pestboss in haven/pathend (`take 63` ohne Schlüssel, Jug und Cagen tot); seit `eat` vor dem Abschnitt ist er grün.
- 23_chains, chains/arches: nach der Spülung steigt ein zweiter Schütze (`fgroad`) auf den Balkon. Die Route zaubert jetzt auch danach (`cast 0 fgroad`); ein Held, der dort auf einem Punkt stehen blieb (siehe `docs/module-kampf.md`, Wiederholung des Angriffsklicks), erschoss die Schützen nie.
- 05_bibliothek: die Truhe mit dem Gold in gno/gnostair öffnete sich nicht, wenn ein Treffer David unterwegs unterbrach (Startwert 1); der Fahrer klickt sie jetzt bis zu viermal an. Ohne dieses Gold hatte David nach der Dublone nur 20 Gold, und 13_faehre meldete "die Glocke schwingt nicht" (`ring 3`); dass der Alte den Glockencode deshalb nicht verkaufte, ist vermutet (30 Gold, nicht an seinem Skript nachgeprüft).
- Teilläufe mit `SILVER_PLAY_FROM` würfeln anders als der volle Lauf (Taktzähler des Autopiloten): wer eine Route ändert, glaubt es erst am vollen Lauf.

## Messungen (Karte #3842)

Ausgangslage: von den Startwerten 1 bis 20 fiel 9 in 06_keller am Feuerdämon (Held tot, Lauf von #3823). Gemessen und geändert, nur im Autopiloten und in den Routen, die Regeln der Engine sind unverändert (Einzelheiten und Belege in `docs/module-kampf.md`, "Feuerdämon im Durchspiel-Lauf"):

- Beim Angriff auf ein Ziel (`attack`) zählt für das Ausweichen nur der Schwung des Ziels. Vorher hielten Imps (1 bis 2 Lebenspunkte je Biss) David vom Hieb auf den Dämon ab. Allein das brachte 18 von 20 Startwerten durch 06_keller (9 und 10 rot).
- Der Held tritt geraden Feuerbällen seitlich aus dem Weg (`Autopilot::sidestep`): 19 von 20.
- Er schlägt zuerst die Imps in 200 Einheiten Nähe, die seinen Hieb aufs Ziel unterbrechen (`Playthrough::harasser`): 20 von 20, danach 50 von 50 (Startwerte 1 bis 50 bis `06_keller`).
- Vollläufe: danach fiel Startwert 10 in 23_chains (`take 68`, Jug und Cagen waren tot, Fuge lebte, David schlug nicht selbst zu). Die Route lässt David dort mit dem Kampf-Bot auf Fuge los (`bot on`, `fight`): Startwerte 1 bis 35 laufen im Vollauf bis zum Abspann, alle ohne Hilfe.
- Die Taktik hängt wie die von #3823 an zwei eigenen Regeln der Engine: Ausweichen verhindert den Schaden einer Hiebanimation, und ein gerader Feuerball trifft nur, wer beim Einschlag am Zielpunkt steht. Sie ändern sich nicht mit dem Startwert, wären aber im Original zu prüfen.
- Knapp bleibt der Dämon weiter: Startwert 9 überlebte ihn zunächst mit einem Lebenspunkt, bevor die Imps zuerst fielen.

## Weg

Weltkarte: sie reist nur zu besuchten Räumen. Die Routen laufen deshalb beim ersten Besuch zu Fuß.

## Hilfen

Keine (Karte #3823, 10.12.2026, Ziel null): der Lauf heilt nicht mehr, setzt nichts, schenkt nichts und springt nirgends hin. Das letzte Heilen (`heal on` in 06_keller, eine Heilung je Lauf in gno/screen2 oder screen4) ist aus der Route, der Test verlangt `helps() == 0`. Eine Einschränkung gehört neben die Null: das Ausweichen verhindert den ganzen Schaden einer Hiebanimation (eigene Regel der Engine, nicht an der Exe belegt, `docs/module-kampf.md`); wäre das Fenster im Original kürzer, kämen Treffer durch, und der Lauf müsste neu gemessen werden. Der Befehl `heal` bleibt im Fahrer, damit ein künftiger Lauf eine Hilfe zählen und nennen kann; keine Route benutzt ihn. Nach dem Lauf gibt der Test eine Zeile "Hilfe: n-mal geheilt in <Raum>" nur aus, wenn es doch eine gab.

Was an die Stelle der Heilung trat, alles mit Spielerbefehlen: der Fahrer isst vor schweren Kämpfen, was im Rucksack liegt (`eat`, nur Davids eigenes Essen, in 05_bibliothek, 06_keller vor dem Feuerdämon und 25_grabung vor den Pestgegnern), kämpft wie ein Spieler, der den Schwung der Gegner sieht (weicht aus, statt nur zu schlagen, `docs/module-kampf.md`, "Der Autopilot im Kampf"), klickt eine Truhe noch einmal an, wenn ein Treffer ihn unterwegs unterbrach, und schickt sich beim Angriff auf einen Blocker nicht alle 8 Takte neu los. Der Fahrer zaubert in 23_chains und 25_grabung gegen Schützen, die nur ein Zauber trifft (`cast`).

Überleveln geht nicht, geprüft für die Karte: Silver hat keine Erfahrungspunkte der Helden, Stufen kommen nur aus `set_char_lvl` an festen Stellen der Handlung (Belege in `docs/module-kampf.md`). Gold hat David bis zur Truhe in gno/gnostair nicht (belegt am Lauf: "Gold 0" in `look` bis 05_bibliothek; der Händler in verdante/exbarrac steht da, aber David kann nichts kaufen; die Beute der Generatoren, Befehl 10, ist nicht umgesetzt), also gibt es auch kein gekauftes Essen vor dem Keller. David startet deshalb mit seinen 96 Lebenspunkten durch Verdante, Haven und den Keller, bis das Skript nach dem Feuerdämon die Stufe setzt (136 Lebenspunkte, voll).

Teilläufe mit `SILVER_PLAY_FROM` können anders ausgehen als der volle Lauf: der Taktzähler des Autopiloten, `bot` und `heal` stehen nicht im Spielstand. Maßgeblich ist der volle Lauf.

Solange ein Raum zu ist, greift der Testfahrer den nächsten erreichbaren Gegner an (wie ein Spieler mit Klick), der Kampf-Bot ruht dann. Die Übungen im Vorspiel macht der Testfahrer nach den Hinweisen des Spiels, er isst Nahrung unter einem Drittel Leben. Die Glocke am Stadttor zieht er mit `ring <Takte>` nach jedem Rückschwung.

06_keller: der Feuerdämon schwebt über dem Becken, die Route schickt David mit `walk` an den Rand neben ihm. Nötig ist das nicht mehr, der Angriffsklick läuft selbst hin (Karte #3502, `docs/module-kampf.md`). Ohne Hilfe (Karte #3516), seit der Türregel auch ohne das Gemüse aus dem Rucksack (das ist vorher aufgegessen). Die Höhe spielt in gno/screen6 keine Rolle (gemessen: David bei y 625, Dämon bei 640). Vermutet: die frühere eigene Regel aus d220742 hatte nur den Verlauf der Kämpfe davor verschoben. Sie ist durch die Regel der Exe ersetzt. Seit die Schadensformel der Exe gilt (`docs/module-kampf.md`, "Schaden von Geschossen und Zaubern"), nimmt ein Feuerball des Dämons nur noch 4 bis 10 Lebenspunkte statt knapp der halben Leiste. Ein beim Tod des Dämons noch lebender `fimp` stirbt durch 133, erst dann wartet das Raumskript nicht mehr auf Gegner (`docs/module-kampf.md`, "Gegner nach einem Endgegner").

Der Kampf-Bot bleibt an Gegnern hängen, die er nicht erreicht (Galerie in spires/steproom, Schützen in rain/cld_rd_3). Die Routen schalten ihn dort ab und zaubern.

Der Lauf hing am Würfel des Kampfs (`CombatSystem::roll`, ein Strom für alles): ein einziger Wurf mehr in einem früheren Kampf kippte später einen anderen. Gemessen am 09.12.2026 (Karte #3583, dragade): mit der alten KI von dragade (gewöhnlicher Gegner) und n - 1 zusätzlichen Würfen beim Ende des Auftritts in spires/window blieb der Lauf bei n = 1, 2, 4, 6, 8 grün und fiel bei n = 3, 5, 7 in 23_chains. Seit Karte #3823 läuft er mit fünf Startwerten (Tabelle "Startwerte"), die Ausfälle der anderen sind in "Messungen" unten; wer Kampfzahlen ändert, prüft deshalb weiter den ganzen Lauf mit mehreren Startwerten (`playthrough_seeds`), nicht nur mit dem Vorgabewert.

Die Taverne nimmt David das Schwert aus der Hand (`char_remove_magic_and_weapons` in rain/tavern01), die Routen legen es mit `equip 16` wieder an (ob 125 es dort seit dem Bau von selbst zurückgibt, ist nicht geprüft).

## Behobene Hänger

Adressen beziehen sich auf die GOG-Exe 1.23. Belegt heißt: an der Exe gelesen und durch den Lauf bestätigt.

| Wo | Ursache | Beleg |
|---|---|---|
| Truhen in Davids Haus leer | `global_inventory_p` wurde ignoriert | 0x48d350 |
| haven/havenadd, David stirbt im Gespräch | 201, 218, 207 fehlten | 0x451df0, 0x452020, 0x4a14d0 |
| Höhle, Zwischenszene endlos | `CLICKED_DOOR` blieb stehen | 0x4997d0 |
| Fackel nicht ausrüstbar | Handlungsgegenstände mit Handplatz | 0x513ab0 |
| gno/entouter, Figur läuft dem Skript davon | Gefährten folgten in Zwischenszenen | vermutet |
| Großvater bleibt im alten Raum | Figuren der Heldenliste ohne Gruppenplatz gehen mit | 0x48a4e0 |
| gno/boilarea nach dem Aufzug | jeder Raum beginnt mit Eingabesystem 1 | 0x4fec80, 0x4f5fe0 |
| gno/screen6 wartet auf Bild 29 | Ringbild der Schleifenanimation zählt mit | vermutet (Bildzähler 0x507370) |
| gno/screen6, Dämon nicht angreifbar | Vorsilbe f aus `create_char` ist ein Gegner | 0x48a4e0, 0x506700 |
| gno/screen6 wartet auf den Tod | eine tote Figur hat Zustand 27 | 0x47e490 |
| Dämon fällt ins Becken | Verhalten 2 (Funktion 83) läuft nie | 0x4515c0, 0x457970 |
| gno/screen6 endet nicht | 193 gilt auch für Nebenfiguren an der Tür | 0x4a1280, 0x4abd50 |
| David stirbt in Rain mit 30 Leben | `set_char_lvl` füllt Leben und Magie, Werte aus den Grundwerten | 0x48bea0 |
| Orakel wartet auf das Horn | 155 und 56 fehlten | 0x4d1660, 0x49ced0 |
| rain/tavpass endlos in der Schlägerei | 263 schaltete die KI ein, Befehlsliste ohne Warten (Opcode 4), Gefährten kämpften in der Zwischenszene | 0x468540, 0x467ea0, 0x451260, 0x45fe60 |
| David geht mit 1 Leben in den Überfall | Treffer im Übungskampf kosten nichts | 0x4bb3a0 |
| rain/temple, Zwischenszene endlos | Hiebe trafen nur Feinde: ein Gegner trifft auch Neutrale; 226 (Opcode 12) und 234 fehlten | 0x47fc70, 0x484490, 0x4a17a0, 0x4ca130 |
| rain/temple, zweite Welle und Chronist fehlen | der verbündete Großvater zählte als Gegner | 0x4c8060, 0x506700 |
| rain/ratunder, Kampf endet nicht | 166 (Befehlsliste auf Halt) fehlte | 0x4683e0 |
| rain/ratunder, Kugeln werden nicht gezählt | 66 fehlte | 0x4f22f0 |
| winter/icecave4, Zwischenszene mit fangus endlos | 83 mit Verhalten 6 und 101 mit Feld 2 fehlten | 0x454960 |
| winter/icecave4, Kampf am Hang ohne Treffer | der Angriffsabstand zählte nur in der Ebene, die Höhengrenze war ein fester eigener Wert | 0x4db180, 0x483aa0, 0x493720 |
| alle Schlösser offen ab haven/havenadd | `open_all_doors` galt als Generalschlüssel; die Mühle und der Weg nach Chains standen deshalb offen | 0x505760, 0x4aa560, 0x4fe1d0 |
| rain/inwiztow, Othias gibt keine Kugel | 20 (`char_drop_item`) fehlte | 0x50ea00 |
| winter/ice_tomb, Kugel des Eises unerreichbar hoch | ein Klick auf einen liegenden Gegenstand setzte `clicked_character` nicht, das Skript wartet darauf und holt die Kugel herunter | 0x49a4e0, 0x498e70 (clicked_character = 0x6d39ec, gelesen in 295 bei 0x4a2970) |
| Szenen mit Wartezeit blieben stehen (251 Aufrufstellen) | Zeitgeber 213, 297, 298 fehlte | 0x4a1570, 0x4a2b20, 0x4a2b40 |
| monarea/gallery2, Reuben lässt den Schlüssel nicht fallen | 179 fehlte | 0x49fa90 |
| winter/palace33, Zwischenszene mit dem Eisdrachen endlos | Verhalten 11 (83) fehlte: das Skript wartet auf KI-Zustand 4 und darauf, dass der tote Drache den Raum verlässt | 0x4589c0, 0x45a3c0 |
| winter/palace33 nach Chains, Spieler kommt nicht wieder an die Reihe | 146 (`create_char_through_door`) fehlte | 0x49f1f0 |
| rain/tavern01, Lebensleiste nach der Schlägerei bei 100000 | Lebenspunkte über dem Maximum hoben es an; die Exe führt es in einem eigenen Feld | 0x48bea0 (+28, +36) |
| atro/atro10, Kugel des Lichts unerreichbar | Teleportfelder (153) fehlten | 0x50c950, 0x50ca20 |
| gno/boilarea, Tür zum Hauswart ging ohne Anlauf | Ausgänge führten trotz Merker 16; ganze Türregel gebaut | 0x4ab1e0, 0x4aa4b0, 0x4aa560, 0x4fdc50 |
| rain/tavern01, Kapitän fragt endlos weiter | 295 galt, solange `clicked_character` stand; es gilt nur im Gespräch, das der Klick begonnen hat | 0x4a2970, 0x49d240 |
| rain/overarch, David bleibt über dem Gegner stehen | Annäherung zielte auf einen Punkt der geraden Linie auf der falschen Ebene und schlug in der Höhe vorbei | eigene Wegwahl, Höhenprüfung nach 0x493720 |
| winter/palace34, Kugel der Erde mit Anzahl 3488 | viertes Argument von 154 ist dort eine Datenadresse; eine Menge haben nur stapelbare Dinge | vermutet (Exe 0x4d1430 legt das Wort im Gegenstand ab) |
| rain/wizard bis verdante/firetree | der Klick auf eine verschlossene Tür schloss auf und führte gleich durch, die Szene am Feuerbaum (und damit Merker 16 an Ausgang 1) lief nie zu Ende | 0x4aa560, 0x4fe110 |
| rain/ray_sec, Gitter bleibt zu | `global_collision_type` wurde nie gesetzt: ein Geschoss, das eine Fläche der Art 18 bis 25 durchstößt, schreibt ihre Art hinein | 0x492930, 0x4952e0, 0x474d50; Zauber sind dieselben Geschosse (0x475eb0) |
| David nach lmetalon/black_in ohne Schwert | 104 und 125 (Ausrüstung merken und wieder anlegen) fehlten; die Exe merkt vier Plätze, hier alles Angelegte | 0x5135d0, 0x5136c0 |
| palace/s_room_2, Tastenrätsel bliebe stehen | Steuerwort 0 hielt eine laufende Raumanimation nicht an; die drei Animationen liefen beim Betreten durch statt auf Bild 2 zu warten (Spielstand 21) | 0x506f10 |
| chains/chain, nach Fuge steht die Eingabe | 52 (`char_stay_behind`) fehlte: nach der Trance beim Mönch blieben die Gefährten weg, das Skript braucht einen zweiten Helden | belegt 0x4cca00 (Eintrag mit Gebiet und Raum); Rückkehr in die Gruppe vermutet |

## Gno (Karte #3503)

Zwei Meldungen sind kein Fehler, belegt an den Laufdaten der Räume (Test `game_gno_split_floors`):

- gno/gnostair: die Truhe liegt auf einem eigenen Boden, den man von gno/courtyrd über die Veranda (Ausgang 3 von gnostair) erreicht. Vom oberen Eingang führt kein Weg hinunter. Nachgespielt ab dem Spielstand 04_gno: Truhe geöffnet, 50 Gold, zwei Äpfel, Gemüse.
- gno/gotolift: der Katapult-Imp steht auf einem Sims ohne Verbindung (die Punkte seiner Streife liegen alle darauf). Er ist nur aus der Ferne zu treffen.

Gebaut: 161 (Tyronis und die Truhe in gno/gnolast, Test `game_create_from_preset`), der Blitz von 207 (`game_gate_lightning`), 248 mit Ring, Bild und Name oben rechts (`items_show_received`). Belege in `docs/funktionen.tsv`. Bilder im Ordner der Karte: `gnolast-tyronis-truhe`, `blitz-havenadd-zacken`, `erhalten`.

Vermutet oder vereinfacht: Aussehen des Blitzes (Zacken, Farben); die Exe stellt mehrere Einblendungen in eine Schlange (bis 16), hier ersetzt die neue die alte; der Ablauf in gno/gnolast nach dem Auftritt hängt an der Befehlsliste (263) für Tyronis und ist nicht nachgespielt.

## Offen

- Zauber enden nicht an Wänden (die Exe schon): ihre Bahn ist nicht die der Exe, `docs/module-magie.md`.
- 52: ob ein Raum eine mit 52 gemerkte Figur (meist der Chronist) beim Wiederkommen selbst noch einmal anlegt, ist nicht geprüft.
- Gold: für die Überfahrt (Schritt 24) reicht das Gold des Laufs erst mit der Truhe in chains/room3.
- Türregel: Gegner in Sonderzuständen der Exe (immer erreichbar) sind nicht nachgebaut, siehe `docs/module-gegenstaende.md`.
- deadgate/boneyrd3 wartet ohne Gefährten für immer (das Skript lässt nur einen Gefährten sprechen). Ob das Original dort ebenso hängt, ist nicht geprüft.
- Teleportfelder: der Effekt der Exe (`0x50c5e0`) fehlt, der Held steht sofort am Ziel; "nur beim Betreten" ist eigene Regel gegen das Hin und Her.
- Der Kampf-Bot bleibt auch in rain/rayjoin, chains/hall, chains/cells und deadgate/shipdock an unerreichbaren Gegnern hängen, die Routen schalten ihn auf den Wegen ab.
- fangus bewacht in der Exe die Tür und hat eigene Angriffe und einen eigenen Tod; hier kämpft er mit der eigenen KI.
- fyimpboss (KI-Art 3) hat seine KI (`docs/module-kampf.md`), kommt aber in keiner Route vor: gno/libarea5 wird im Lauf nicht gekämpft.
- Abspann-Bildschirm (`docs/module-ablauf.md`): nachgebaut, offen ist die Lage der Bilder. Die GOG-Exe liest die x/y-Werte ihrer Bildtabelle nicht, und ein Aufruf, der das Bild auf den Schirm bringt, fand sich statisch nicht. Zu klären nur am laufenden Original.
- Ein Treffer bricht hier den Gehbefehl eines Helden ab (23_chains klickt deshalb zweimal). Ob die Exe das auch tut, ist nicht geprüft.
- Raumanimationen mit Merker 0x80000000 zeigen in der Exe vor dem Start kein Bild (0x506f10), hier das erste.
- verdante/swamp3: Truhe geplündert, ob der Endkampf dort vollständig abläuft, ist nicht geprüft.
- winter/ice_tomb: die Effekte über dem Sarg laufen weiter (303 fehlt).
- monarea/gallery1 und gallery2: Gefährten gehen mit in die Rückblende, 241 (Durchsichtigkeit) und der Blitz von 179 fehlen.
- Der Lauf hängt noch ein wenig am Würfel: die Startwerte 1 bis 35 laufen bis zum Abspann (Abschnitte "Messungen"). Knapp sind außerdem der Dämon selbst, chains/bigroom7 (die Gruppe kann an den fgroad sterben, 17_kloster geht deshalb weiter den Umweg über die Wache) und die Pestgegner in 25_grabung.
- rain/inwiztow: 85 (`char_use_item_type`) und 231 (`char_cast_at_pos`) fehlen, Othias zaubert nicht sichtbar.
- Befehlslisten: Opcode 34 braucht 149 (Figurenton, nicht umgesetzt), Opcode 27 spielt nur das Sprungbild und versetzt die Figur nicht.
- Eine Kugel im Rucksack wird jetzt der Magie gemeldet (eigene Lösung); abgegebene Kugeln (97, 142) bleiben bekannt.
- Befehlslisten: Opcode 37 (aufheben) geht sofort weiter, die Exe wartet, bis der Gegenstand nicht mehr am Boden liegt (0x467e50).
- rain/river: zwei Türflächen tragen die Ausgangsnummer 3 mit verschiedenen Zielen, die Engine nimmt immer die erste. Was das Original tut, ist nicht geprüft.
- Feuerdämon: die Abwehr gegen den Eisstab (`dbdefend`, Geschossart 7) fehlt.

## Fehlender Raum winter/inturt (Karte #3501)

winter/turt Ausgang 1 führt nach winter/inturt. Den Raum gibt es nicht; `levels.sct` hat für ihn Wort 12 des Raumsatzes (Byte 0x30) auf 2, nach dem Fehlertext der Exe "Tagged As Deleted In 'Levels.c'". Die Vermutung, das Spiel beende sich, war falsch: `GameSession::tick` fing den Fehler schon ab. Nur lief vorher das Abschlussskript des alten Raums (in winter/turt zählt es den Raumzustand hoch).

Das Original (belegt, GOG 1.23): `load_scene` (0x4fec80) baut den Pfad der PAK und ruft 0x4fdd40; solange sich die Datei nicht öffnen lässt, steht "Please insert Silver CD" auf dem Schirm, ESC beendet das Programm (0x4a93d0). Die Ausgangslogik (0x4aa560, 0x4ab9c0) prüft das Ziel nicht.

Hier (eigene Regel, weil das Spiel nicht enden soll): fehlt die PAK des Zielraums, bleibt es beim laufenden Raum, noch vor dessen Abschlussskript, mit einer Zeile im Protokoll. Test `game_missing_room`.

## Schaufenster: Leerlauf wird vorgespult

Beim Zuschauen am 07.12.2026: "hängt bei 45". Der Fahrer wartet an drei Stellen die vollen 12.000 Takte vor einem Ausgang, den die Gegnerregel nie öffnet (zweimal `gno/entrance` Ausgang 3 mit Merker 16, einmal `rain/tavern01`), und nimmt dann den Umweg. Die Wartezeit zu kürzen ändert die Kämpfe danach (David starb in `06_keller`), darum bleibt der Lauf auf den Takt gleich und nur das Schaufenster spult vor, wenn der Held steht, niemand Lebenspunkte verliert, kein Dialog und kein Film läuft (`app/showcase.cpp`). Gemessen bis Takt 33.000: 11.507 Takte vorgespult.
