# Durchspiel-Lauf

Regel (07.12.2026): "Niemand darf schummeln, alles mit realen Mitteln, damit die komplette Logik getestet wird. RPGs kann man gern im God-Mode spielen." Heilen ist erlaubt, wenn es markiert und gezählt wird, und der Lauf braucht es seit dem Nahkampfschaden der Exe (Abschnitt "Hilfen", Karte #4091). Alles andere (Wege, Rätsel, Schlüssel, Dialoge, Raumwechsel) läuft über Spielerbefehle. Kein Raumsprung, kein gesetztes Flag, kein geschenkter Gegenstand. Klickflächen (`zone`) gelten nur, wenn kein Dialog die Eingabe sperrt und die Fläche im Bild liegt; sonst läuft der Held erst hin.

Ein Test spielt das Spiel vom neuen Spiel an in Spielreihenfolge durch, nur mit Handlungen, die auch ein Spieler hat: laufen, Ausgang benutzen, ansprechen, Klickfläche, Gegenstand benutzen und ausrüsten, kämpfen, Dialog beantworten. Kein `debug_goto`, keine gesetzten Skriptvariablen. Karte #3297, Stand 07.12.2026.

## Aufruf

```
SILVER_BACKGROUND=1 .local/bin/silver_test.exe "C:/GOG Games/Silver" playthrough
SILVER_BACKGROUND=1 .local/bin/silver_test.exe "C:/GOG Games/Silver" playthrough_seeds
```

`playthrough_seeds` spielt den ganzen Lauf mit den Startwerten 1 bis 10, 22, 42 und 52 des Zufalls (Spielstände im Speicher, je rund 20 Sekunden, `SILVER_PLAY_SEEDS=<n>` für mehr, `21-40` für einen Bereich, so lassen sich viele Startwerte auf mehrere Prozesse verteilen; `SILVER_PLAY_SHARD=<i>/<n>` behält davon nur jeden n-ten ab dem i-ten, so verteilt `tools/run_tests.py` den Fall auf sieben Prozesse) und verlangt für jeden den Abspann mit höchstens 55 gezählten Heilungen (`kMaxHelps`). Startwert 22 hält die Grenze der Abwehr fest (Karte #4085): in gno/gotolift holten zwei Imps abwechselnd aus, der Autopilot wich 12000 Takte lang nur aus und schlug nie zu; nach 600 Takten Abwehr ohne eigenen Hieb lässt er sie jetzt eine Weile (`Autopilot::dodge_swing`). Am 17.12.2026 gemessen änderte das unter den Startwerten 1 bis 60 nur den Lauf von 22. With the Russian data seed 5 stalled in the same way at a golem in 25_grabung (card #5611, `docs/kampf/gruppen-autopilot.md`). Wie alle Tests mit Spieldaten wird er ohne sie übersprungen.

- Routenfahrer `engine/game/playthrough.{h,cpp}`, Test `tests/test_playthrough.cpp`, Route je Abschnitt in `tests/playthrough/NN_name.route` (der Test liest sie zur Laufzeit, Änderungen an der Route brauchen für ihn keinen Neubau). Neue Befehle stehen in `Playthrough::command`, neue Abschnitte in `playthrough_sections`.
- Nach jedem Abschnitt liegt ein Spielstand in `.local/playthrough/NN_name.sav`, der Test lädt ihn gleich wieder. Das Protokoll der Engine steht in `.local/playthrough/playthrough.log`.
- Ein Lauf ab einem Spielstand verläuft wie der volle (Karte #3983, Test `playthrough_resume_equals_full`): neben `<abschnitt>.sav` liegt `<abschnitt>.driver` mit den Zählern des Fahrers (Schrittzähler und Ausweichmerker des Autopiloten, geübter Handgriff, Hilfe), die der Spielstand nicht kennt. Der Zufall steckt schon im Spielstand. Dieselben Takte am Ende jedes Abschnitts, ob von vorn oder ab einem Stand gespielt. Im Schaufenster: `-showcase -autopilot-from <abschnitt> -autopilot-to <abschnitt> [-autopilot-saves <ordner>]` (Vorgabe im Entwicklungsbau `.local/playthrough` neben `.local/bin`, dort legt es auch der Test ab; neben einer `re-silver.exe` aus Setup oder Zip `playthrough\` im eigenen Ordner); die Läufe mit `-autopilot-to` schreiben die Stände dorthin.
- `SILVER_PLAY_FROM=<abschnitt>` beginnt beim Spielstand davor, `SILVER_PLAY_TO=<abschnitt>` hört dort auf. `SILVER_PLAY_SEED=<n>` wählt den Startwert des Zufalls (Vorgabe 1) und legt die Spielstände in `.local/playthrough/seed<n>/` ab, damit sich die Läufe nicht überschreiben.
- Der Startwert (`GameSession::set_seed`, Schalter `-autopilot-seed <n>` bei `silver.exe -autopilot` und `-showcase`, im Launcher auf der Seite Workshop "Random seed") gilt ab dem neuen Spiel für den Würfel des Kampfs (`CombatSystem::rng_`), den der Magie (`MagicSystem::rng_`), die Würfel der Gegnergeneratoren und die Wahl der Befehlslisten (`CharScripts::roll`). Der Vorgabewert 1 lässt alle bei ihren festen Anfangswerten (`seed_salt()` ist 0), sein Lauf ist also derselbe wie vor dem Schalter. Eine geladene Spielstand-Datei bringt ihre Würfelstände selbst mit.
- `load <abschnitt>` in einer Route macht beim Spielstand jenes Abschnitts weiter (Zweig), `cast <kugel> <figur>` zaubert auf alle passenden Figuren, `door <n>` klickt den Ausgang an; an einem Schloss wartet der Fahrer, bis der Held dort aufgeschlossen hat.
- Der Befehl `look` in der Route gibt Figuren, Ausgänge, Klickflächen, Rucksack und nicht umgesetzte Skriptfunktionen aus, bei einem Hänger passiert das von selbst.

## Video aufnehmen (Karte #3887)

```
.local/bin/silver.exe -data "C:/GOG Games/Silver" -showcase -showcase-record D:/videos/silver.mp4
```

Derselbe Lauf unsichtbar als MP4 (1920x1080, 30 Bilder je Sekunde, AAC-Ton), oben rechts der Schritt. `ffmpeg` muss im PATH sein. Je Takt gehen ein Bild und genau die 1470 Tonproben dieses Takts an ffmpeg (`re::VideoRecorder` aus anvil, `app/showcase.cpp`), Bild und Ton bleiben also gleich lang, egal wie schnell gerechnet wird. Farbe: BT.709, getaggt (`-crf 18 -preset slow`). `-showcase-tempo x` macht aus jedem x-ten Takt ein Bild (`re::VideoPacer`): das Video läuft x-fach schnell, die Logik und die Takte bleiben unverändert. Takte mit gesprochener Dialogzeile geben immer ein Bild (Sprache in 1x, die Zeile endet nach Takten), der Mischer zählt in Videozeit, derselbe Effekt beginnt je Bild nur einmal (Test `audio_once_per_frame`). Die Aufnahme mischt mit halber Lautstärke, bei voller lagen 0,6 % aller Proben am Anschlag (ffmpeg `volumedetect`, Lauf mit Startwert 36). `-showcase-nomusic` lässt die Hintergrundmusik weg, Effekte und Sprache bleiben (Test `audio_showcase_nomusic`, für YouTube immer). Im Video steht oben rechts nur der Schritt. Das Bild ist Breitbild ohne Ränder (`engine/game/wide_camera.h`): in 640x480-Räumen ein Ausschnitt 640x360, der senkrecht dem Helden folgt und nie über das Originalbild hinausgeht, in größeren Räumen bis 853x480. Der Hintergrund wird bilinear auf 1920x1080 vergrößert, Figuren und Schatten werden in dieser Auflösung gerechnet (`RoomScene::draw` mit `zoom`), Effekte und Oberfläche liegen vergrößert darüber. Die Logik sieht davon nichts, ihr Sichtfenster bleibt 640x480. Leerlauf wird ab der zehnten Sekunde herausgeschnitten (Bedingung wie unten beim Schaufenster), Filme entfallen, am Ende steht 5 Sekunden das letzte Bild. Während der Aufnahme liegen `<datei>.video.mkv`, `<datei>.audio.s16le` und `<datei>.ffmpeg.log` daneben; bei Erfolg verschwinden sie, bei einem Fehler bleiben sie liegen.

## Zusehen (Schaufenster, Karte #3551)

```
.local/bin/silver.exe -data "C:/GOG Games/Silver" -showcase [-showcase-window x,y,b,h] [-showcase-speed n] [-showcase-sound] [-showcase-hold]
```

Dieselbe Route mit demselben Fahrer im Fenster (`app/showcase.cpp`, re-playbook Abschnitt 31, alle Spiele zusammen: `re-playbook/tools/showcase.py`). Oben rechts stehen Schritt n von allen und die Zahl der Hilfen, am Ende "fertig, Hilfen: n" für 10 Sekunden, dann schließt das Fenster selbst (mit `-showcase-hold` bleibt es, ein Abbruch bleibt immer stehen); Esc beendet. Nach einem Abbruch ist der Exitcode 1, sonst 0.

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

Card #5813, measured on 23.12.2026 (macOS, GOG 1.23 German) with seeds 1 to 200: all reach the credits, with at most 40 counted heals (28 on average, section "Hilfen"). Seeds 1 to 60 needed 1856 heals before the parry roll (61 at most) and 1654 with it (40 at most). Card #5790 brought all 200 seeds to the credits. Before that card 199 did: seed 162 stood in chains/bigroom7 for 12000 ticks, five lizards around David, because he spread his few blows over all of them. Now he strikes the weakest foe in reach first (`docs/kampf/gruppen-autopilot.md`). Seeds 71, 83 and 183, which missed the credits under the old damage rule of our own (card #4087), passed already before the change. Single seed: `SILVER_PLAY_SEED=<n>` with the test `playthrough`.

Card #5997 (foes circle their target, `docs/module-kampf.md`, "Parry roll"), seeds 1 to 200: all reach the credits with 2807 heals, 14.0 on average and 18 at most; seeds 1 to 60 take 847 (14.1 on average, 17 at most), as before. Two seeds first got stuck because waiting foes live longer: in lmetalon/metleft (53) David stood below a bat out of reach while the last guard fought a companion, now the driver strikes foes on the ground first; in winter/icecave4 (148) he clicked the door while two wampas were alive, now `10_winter.route` fights them to the end first.

Card #5989 (attack round, `docs/module-kampf.md`, "Parry roll"), seeds 1 to 60: all reach the credits with 847 heals, 14.1 on average and 18 at most. Before it, after card #5974, it was 16.1 on average and 20 at most.

SIL-7802 (a commanded dodge halves the damage, `docs/module-kampf.md`), measured on 30.12.2026 with seeds 1 to 20: all reach the credits with 490 heals, 24.5 on average and 29 at most. On the commit before it the same seeds took 294, 14.7 on average and 17 at most: the driver dodges a lot, and each dodged blow now costs life.

| Startwert | Takt am Ende | Hilfen |
|---|---|---|
| 1 (Vorgabe) | 389678 | 22 |
| 2 | 384218 | 23 |
| 3 | 388206 | 24 |
| 4 | 384770 | 24 |
| 5 | 384214 | 23 |
| 6 | 393534 | 24 |
| 7 | 383910 | 23 |
| 8 | 388934 | 27 |
| 9 | 387110 | 25 |
| 10 | 386898 | 26 |
| 11 | 384626 | 25 |
| 12 | 383062 | 26 |
| 13 | 390942 | 29 |
| 14 | 387790 | 26 |
| 15 | 386950 | 25 |
| 16 | 390146 | 22 |
| 17 | 390150 | 24 |
| 18 | 390026 | 26 |
| 19 | 382542 | 22 |
| 20 | 385902 | 24 |

Startwert 12 blieb mit der Beute der Generatoren (Karte #4093) zunächst in chains/room2 hängen: ein Fehler der Türregel, den auch die Exe hat (`docs/module-gegenstaende.md`, "Türregel"). Die Takte ändern sich mit jeder Änderung an Kampf, Magie, Generatoren, Autopilot oder Route.

## Weg

Weltkarte: sie reist nur zu besuchten Räumen. Die Routen laufen deshalb beim ersten Besuch zu Fuß.

## Hilfen

Nur Heilen, gezählt (Karte #4091). Seit der Nahkampf den Schaden der Exe macht (`docs/module-kampf.md`), übersteht der Autopilot die Kämpfe ab den Imps und Golems von Gno nicht mehr: David macht mit dem schnellen Hieb 4 Schaden gegen 30 Lebenspunkte eines Golems und hat bis dahin weder Gold noch genug Essen. Versucht ohne Erfolg (je 11 Startwerte): Ausfall statt schnellem Hieb, Schwünge in der Menge, den Schamanen zuerst. Die Route schaltet deshalb mit `heal on` in 05_bibliothek die Hilfe ein, sie gilt bis zum Ende: wer von den Helden oder der Großvater (kämpft mit, steht nicht in der Gruppe, sein Fall beendet das Spiel) unter ein Drittel der Lebenspunkte fällt und nichts zu essen hat, wird voll geheilt. Ein bewusstloser Held steht durch die Heilung auch wieder auf, ein Teil der gezählten Heilungen ist also ein Wiederbeleben. Nach dem Lauf nennt der Test je Raum eine Zeile "Hilfe: n-mal geheilt in <Raum>". Sonst setzt, schenkt und überspringt der Lauf nichts. Das Ausweichen halbiert den Schaden wie in der Exe (`docs/module-kampf.md`). Without the heals 12 of 12 seeds fail in gno/screen2 (22.12.2026, with the loot of card #4093 and the better defence of card #4087). Since card #5813 foes and companions parry or dodge by the dice roll of the exe (`docs/module-kampf.md`, "Parry roll"). The soldiers of Verdante now parry David's weak blows, so 02_dorf has the heals on as well: without them 1 of 60 seeds came to the gate of Haven with one hit point and was knocked out in the scene.

What lowers the number of heals with player commands: `equip best` takes the melee weapon in David's bag that strikes hardest at his level (`Playthrough::best_weapon`). Every weapon has a level limit (word 21); the short sword stops at level 1 and does 4 damage per quick strike for the whole game, so the routes from 10_winter on change swords as a player would.

Vor der Heilung kommt alles mit Spielerbefehlen: der Fahrer isst vor schweren Kämpfen, was im Rucksack liegt (`eat`, nur Davids eigenes Essen, in 05_bibliothek, 06_keller vor dem Feuerdämon und 25_grabung vor den Pestgegnern), kämpft wie ein Spieler, der den Schwung der Gegner sieht (weicht aus, statt nur zu schlagen, `docs/module-kampf.md`, "Der Autopilot im Kampf"), klickt eine Truhe noch einmal an, wenn ein Treffer ihn unterwegs unterbrach, und schickt sich beim Angriff auf einen Blocker nicht alle 8 Takte neu los. Der Fahrer zaubert in 23_chains und 25_grabung gegen Schützen, die nur ein Zauber trifft (`cast`).

Überleveln geht nicht, geprüft für die Karte: Silver hat keine Erfahrungspunkte der Helden, Stufen kommen nur aus `set_char_lvl` an festen Stellen der Handlung (Belege in `docs/module-kampf.md`). Gold hat David bis zur Truhe in gno/gnostair nicht (belegt am Lauf: "Gold 0" in `look` bis 05_bibliothek; der Händler in verdante/exbarrac steht da, aber David kann nichts kaufen; die Beute der Generatoren, Befehl 10, enthält nirgends Gold, `docs/kampf/gruppen-autopilot.md`), also gibt es auch kein gekauftes Essen vor dem Keller. David startet deshalb mit seinen 96 Lebenspunkten durch Verdante, Haven und den Keller, bis das Skript nach dem Feuerdämon die Stufe setzt (136 Lebenspunkte, voll).

Solange ein Raum zu ist, greift der Testfahrer den nächsten erreichbaren Gegner an (wie ein Spieler mit Klick), der Kampf-Bot ruht dann. Die Übungen im Vorspiel macht der Testfahrer nach den Hinweisen des Spiels, er isst Nahrung unter einem Drittel Leben. Die Glocke am Stadttor zieht er mit `ring <Takte>` nach jedem Rückschwung.

06_keller: der Feuerdämon schwebt über dem Becken, die Route schickt David mit `walk` an den Rand neben ihm. Nötig ist das nicht mehr, der Angriffsklick läuft selbst hin (Karte #3502, `docs/module-kampf.md`). Ohne Hilfe (Karte #3516), seit der Türregel auch ohne das Gemüse aus dem Rucksack (das ist vorher aufgegessen). Die Höhe spielt in gno/screen6 keine Rolle (gemessen: David bei y 625, Dämon bei 640). Vermutet: die frühere eigene Regel aus d220742 hatte nur den Verlauf der Kämpfe davor verschoben. Sie ist durch die Regel der Exe ersetzt. Seit die Schadensformel der Exe gilt (`docs/module-kampf.md`, "Schaden von Geschossen und Zaubern"), nimmt ein Feuerball des Dämons nur noch 4 bis 10 Lebenspunkte statt knapp der halben Leiste. Ein beim Tod des Dämons noch lebender `fimp` stirbt durch 133, erst dann wartet das Raumskript nicht mehr auf Gegner (`docs/module-kampf.md`, "Gegner nach einem Endgegner").

Der Kampf-Bot bleibt an Gegnern hängen, die er nicht erreicht (Galerie in spires/steproom, Schützen in rain/cld_rd_3). Die Routen schalten ihn dort ab und zaubern.

Der Lauf hing am Würfel des Kampfs (`CombatSystem::roll`, ein Strom für alles): ein einziger Wurf mehr in einem früheren Kampf kippte später einen anderen. Gemessen am 09.12.2026 (Karte #3583, dragade): mit der alten KI von dragade (gewöhnlicher Gegner) und n - 1 zusätzlichen Würfen beim Ende des Auftritts in spires/window blieb der Lauf bei n = 1, 2, 4, 6, 8 grün und fiel bei n = 3, 5, 7 in 23_chains. Seit Karte #3823 läuft er mit fünf Startwerten (Tabelle "Startwerte"), die Ausfälle der anderen sind in "Messungen" unten; wer Kampfzahlen ändert, prüft deshalb weiter den ganzen Lauf mit mehreren Startwerten (`playthrough_seeds`), nicht nur mit dem Vorgabewert.

Die Taverne nimmt David das Schwert aus der Hand (`char_remove_magic_and_weapons` in rain/tavern01), die Routen legen mit `equip best` wieder eine Waffe an (ob 125 es dort seit dem Bau von selbst zurückgibt, ist nicht geprüft).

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
- The run still depends on the dice of the fights (section "Startwerte"). Before the damage of the exe (card #4091), 197 of the seeds 1 to 200 reached the credits without help. Ältere Messungen: `docs/archiv/durchspielen-verlauf.md`, "Messungen". Knapp sind außerdem der Dämon selbst, chains/bigroom7 (die Gruppe kann an den fgroad sterben, 17_kloster geht deshalb weiter den Umweg über die Wache) und die Pestgegner in 25_grabung.
- rain/inwiztow: 85 (`char_use_item_type`) und 231 (`char_cast_at_pos`) fehlen, Othias zaubert nicht sichtbar.
- Befehlslisten: Opcode 34 braucht 149 (Figurenton, nicht umgesetzt), Opcode 27 spielt nur das Sprungbild und versetzt die Figur nicht.
- Eine Kugel im Rucksack wird jetzt der Magie gemeldet (eigene Lösung); abgegebene Kugeln (97, 142) bleiben bekannt.
- Befehlslisten: Opcode 37 (aufheben) geht sofort weiter, die Exe wartet, bis der Gegenstand nicht mehr am Boden liegt (0x467e50).
- rain/river: zwei Türflächen tragen die Ausgangsnummer 3 mit verschiedenen Zielen, die Engine nimmt immer die erste. Was das Original tut, ist nicht geprüft.

## Schaufenster: Leerlauf wird vorgespult

Beim Zuschauen am 07.12.2026: "hängt bei 45". Der Fahrer wartet an drei Stellen die vollen 12.000 Takte vor einem Ausgang, den die Gegnerregel nie öffnet (zweimal `gno/entrance` Ausgang 3 mit Merker 16, einmal `rain/tavern01`), und nimmt dann den Umweg. Die Wartezeit zu kürzen ändert die Kämpfe danach (David starb in `06_keller`), darum bleibt der Lauf auf den Takt gleich und nur das Schaufenster spult vor, wenn der Held steht, niemand Lebenspunkte verliert, kein Dialog und kein Film läuft (`app/showcase.cpp`). Gemessen bis Takt 33.000: 11.507 Takte vorgespult.

## Verlauf

| Abschnitt | Datei |
|---|---|
| Messungen (Karte #3823) | `docs/archiv/durchspielen-verlauf.md` |
| Messungen (Karte #3842) | `docs/archiv/durchspielen-verlauf.md` |
| Behobene Hänger | `docs/archiv/durchspielen-verlauf.md` |
| Gno (Karte #3503) | `docs/archiv/durchspielen-verlauf.md` |
| Fehlender Raum winter/inturt (Karte #3501) | `docs/archiv/durchspielen-verlauf.md` |
