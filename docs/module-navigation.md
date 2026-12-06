# Modul Navigation: Laufen, Ausgänge, Raumwechsel

Stand 02.12.2026, GOG-Fassung 1.23 deutsch, alle 308 PAK unter `silver/levels/` und `levels/levels.sct`. Meilenstein 2 (Ausgänge, Raumwechsel) und 4 (Laufen per Maus). Code: `engine/world/room_walk.h/.cpp` (Laufdaten aus Abschnitt 4), `engine/world/navigation.h/.cpp` (Mausstrahl, Wegsuche, Bodenhöhe), `engine/world/exits.h/.cpp` (Gebietstabelle, Ausgänge, Ankunft), Ansicht `app/nav_view.h/.cpp`, Test `tests/test_navigation.cpp` (Filter `navigation`). Grundlage: `docs/module-room.md` (Abschnitt 4, Kamera aus Abschnitt 5).

"Belegt" heißt: an allen 308 PAK geprüft und im Test festgehalten, oder einmalig mit Python über alle PAK gezählt (Skripte im Scratchpad, nicht im Repo, Zahlen unten genannt) und am Bild gegengeprüft. "Vermutet" heißt: Deutung ohne Gegenprobe. "Offen" heißt: gelesen oder übersprungen, Bedeutung unbekannt.

## Quellen

- Eigene Analyse der entpackten Abschnitte 4 aller 308 PAK (statistisch über alle Räume, dann als Bild geprüft).
- silver-reversing-sct von nadavshemesh (`b4a1a8d`, ohne Lizenz, nur gelesen): `docs/catalog/functions.md` (Namen `char_walk_to` 24, `create_waypoint` 8, `char_exit_door` 44, `set_scene_overwrite_act` 279, nach eigener Angabe teils geraten), `docs/catalog/levels.md` (Gebiets- und Raumnummern), `out/levels.tsct` und `out/boilarea.tsct` als Gegenprobe. Nichts übernommen.
- Wegsuche und Glättung sind allgemeine Verfahren (A*, Ohrenschneiden, Trichterverfahren "simple stupid funnel" nach Mikko Mononen), eigenständig geschrieben, nicht aus dem Original abgeleitet.

## Abschnitt 4: Laufdaten

Ergänzt die Tabelle in `docs/module-room.md`. Die Laufdaten stehen im Kopf (Türen) und im Rest nach den Ecken.

| Lage | Inhalt | Stand |
|---|---|---|
| 0x02c | u32: erste Türfläche | in 292 Räumen der Index der ersten Fläche mit Flag 3, in 16 anderen offen |
| 0x030 | 8 Plätze zu 128 Byte: Türsätze, Zahl K bei 0x28 | belegt; bei K > 8 stehen nur 8 (palace/s_room_2 hat K = 10, Platz 9 und 10 lägen im Block bei 0x430) |
| Rest + 0 | D Ebenennormalen f32[3] (D = Zahl bei 0x438) | belegt |
| danach | E Sätze zu 60 Byte (E = Zahl bei 0x440) | Größe belegt, Inhalt offen |
| danach | Kopf 11 x u32: Bodenzahl, Randkanten R, Stufen S, Übergänge P, 0, 6 Zeiger oder 0 | belegt (Bodenzahl in allen 308) |
| danach | P Übergänge zu 36 Byte | belegt |
| danach | R Randkanten zu 40 Byte | belegt |
| danach | S Stufen zu 48 Byte | belegt |
| danach | 4 Wörter (297 Räume, sonst 14 oder 24), dann Knotensätze je Boden, variabel lang | offen |

### Ebenen

Die Gruppe einer Fläche (`RoomFace::group`, oberes u16 des letzten Flächenworts) ist ihr Ebenenindex. Belegt: die Flächennormale (Newell) ist bei 340.146 von 340.492 Flächen parallel zur Normale ihrer Gruppe (Test; 30 Flächen sind entartet), und `n . v + plane_d = 0` gilt bei 340.117. Damit ist die Bodenhöhe an (x, z): `y = -(d + nx x + nz z) / ny` (`NavMesh::height_at`). Eigener Befund (Python): die Eckenfolge der Flächen läuft meist gegen die Normale (333.791 gegen 6.400 Flächen).

### Böden, Übergänge, Stufen, Randkanten

Böden sind die Flächen mit Flag-Low-Byte 1 in Flächenreihenfolge; ihr Rang ist die Bodennummer, auf die sich alle Sätze beziehen (belegt über die Übergänge).

- Übergang (36 Byte): Eckindex v0, v1, Normale f32[3], Boden a, Boden b, Länge u32, Merker u32. Belegt: die Kante liegt in 14.733 von 14.734 Fällen auf einer Kante beider Böden (Test), die Länge stimmt in 14.705 (Python). Übergänge verbinden nur Böden mit gemeinsamen Eckindizes; die Zahl P ist in 224 Räumen genau die Zahl solcher Kanten (Python). Merker 1 kommt 303-mal vor (offen).
- Randkante (40 Byte): v0, v1, Normale f32[3] (waagrecht), zweiter Vektor f32[3] (senkrecht zur Normale), Länge u32, Art u32. Belegt: R ist in 202 Räumen genau die Zahl der Bodenkanten, die zu nur einem Boden gehören (Python), die Länge stimmt in 44.022 von 44.433 (Test). Art meist 1 (44.125), auch 0, 2, 3 (offen).
- Stufe (48 Byte): Boden a, Boden b, Randkante a, Randkante b, zwei Normalen, u32 0, u32 Art (meist 2). Belegt: Randkante a liegt auf Boden a und b auf b in allen 6.753 Sätzen (Test), die beiden Kanten liegen in der Draufsicht auf einer Linie (Abstand unter 3 Einheiten in allen, Python), der Höhenunterschied liegt meist bei 20 bis 30 (3.218) oder 50 und mehr (2.659). Am Bild sind es Treppenstufen (`nav-chains-bigroom7-stufen.png`: jede Stufe ein Boden, orange die Stufen).

Erst Übergänge und Stufen zusammen ergeben zusammenhängende Laufgebiete: 243 von 308 PAK bilden ein einziges Gebiet (Test); allein über gemeinsame Eckindizes zerfiele chains/bigroom7 in 84 Teile. Die übrigen Räume haben abgetrennte Böden (Laufstege, Simse), die vermutlich nur über Skripte erreichbar sind.

Vermutet: die Knotensätze nach den Stufen sind das Laufnetz des Originals (je Boden ein Satz mit Mittelpunkt, Flächenindex, Zeigern und Listen, die auf Übergänge und Randkanten zeigen, z. B. gno/boilintr Boden 0 mit Randkanten 17, 18, 19). Für die Engine nicht nötig, Wegsuche und Kollision gehen über Böden, Übergänge und Stufen.

Offen: Raster (Größe belegt, `docs/module-room.md`; vermutet Suchhilfe für Strahl und Kollision, die Engine prüft alle Böden, das reicht), die E-Sätze (Punkt, Richtung, Zahlen; gno/boilintr hat 2), die Dreiecksliste (je Ecke zwei u16; das erste wird über Flächen hinweg geteilt, vermutet Texturkoordinaten, keine Zerlegung der Flächen).

## Türen und Ausgänge

### Türflächen

Flächen mit Flag-Low-Byte 3 sind Türflächen (Ausgänge). Ihr Wort `RoomFace::unknown` trägt das Ziel (belegt, Python über alle PAK, Kern im Test):

| Byte | Inhalt |
|---|---|
| 0 | Zielgebiet: Index in die Gebietstabelle von levels.sct |
| 1 | Zielraum: Index in die Raumtabelle des Zielgebiets |
| 2 | Ausgangsnummer im Zielraum (dort kommt man an) |
| 3 | untere 4 Bit: eigene Ausgangsnummer; obere 4 Bit: Index des Türsatzes |

Belege: 753 Türflächen; das Ziel ist ein vorhandener Raumordner in 752 Fällen (einzige Ausnahme winter/turt nach winter/inturt, den Ordner gibt es nicht); die Zielausgangsnummer kommt im Zielraum in 731 von 752 Fällen vor; der Zielausgang führt in 681 von 731 Fällen genau zurück auf den eigenen Ausgang (Test). Der Türsatz-Index ist je Raum eindeutig (alle 308) und läuft in 286 Räumen genau von 0 bis K-1. Die Zuordnung der beiden Hälften von Byte 3 ist damit belegt: nimmt man die oberen 4 Bit als Ausgangsnummer, führen nur 273 statt 631 von 698 Ausgängen zurück (Python), und der Türsatz zu den oberen 4 Bit liegt an der Türfläche (Python: in allen 284 Fällen mit verschiedenen Hälften liegt seine Mitte näher an der Flächenmitte als der Satz zu den unteren 4 Bit; Bilder). Mehrere Türflächen können dieselbe Ausgangsnummer tragen (breite Ausgänge, z. B. chains/bigroom7 Ausgang 1 aus zwei Flächen).

Beispiel gno/boilarea (Test `navigation_boilarea`): Fläche 1638 `0x11000103` = Ausgang 1 nach GNO Raum 1 (boilintr), Ankunft dort Ausgang 0; Fläche 1639 `0x00001003` = Ausgang 0 nach Raum 16 (screen1); Fläche 1640 `0x22010a03` = Ausgang 2 nach Raum 10 (goingdwn), Ankunft Ausgang 1. Das Raumskript ruft `set_scene_overwrite_act("gno", "boilintr", 1)` (silver-sct-Name), also Ausgang 1 zu boilintr wie in der Geometrie. Was das dritte Argument genau ist (eigener Ausgang oder Ankunft) und wie die Skripte Ziele umlenken, ist offen (dasselbe Skript nennt auch veranda und teleroom).

Vermutet nach silver-sct: `char_exit_door(figur, n)` schickt eine Figur durch Ausgang n (die eigene Nummer aus Byte 3).

Nebenbefund: Benachbarte Räume teilen in GNO ein Weltkoordinatensystem (Türmitten gegenüberliegender Ausgänge 30 bis 350 Einheiten auseinander), in anderen Gebieten nicht (Python: nur 256 von 619 Türsätzen der Art 1 haben eine Tür eines anderen Raums im selben Gebiet näher als 400). Die Verknüpfung kommt deshalb aus den Türflächen, nicht aus der Lage.

### Türsätze

128 Byte: u32 Art, 31 x f32. Art 1 bei 619, 0 bei 174 Sätzen; Plätze ohne Türfläche haben oft Art 0 oder sind leer (Mitte 0, 0, 0). Gelesene Felder (`DoorRecord`):

| f32 | Name im Code | Befund |
|---|---|---|
| 0 bis 2 | Punkt A | auf einem Boden in 569 von 619 Sätzen der Art 1 (Python), nahe der Schwelle |
| 3 bis 5 | Punkt B | auf einem Boden in 617 von 619 Sätzen der Art 1 (Python) |
| 6 bis 8, 12 bis 14 | Normalen | waagrecht, Richtung uneinheitlich |
| 9 bis 11 | Punkt C | auf einem Boden in 618 von 619 (Python); im Zielraum liegt C in 702 von 731 Ankünften auf einem Boden (Test) |
| 15 bis 17 | Mitte | auf einem Boden in 609 von 619 (Python); Laufziel zum Hinausgehen (`RoomExit::walk_to`) |
| 18 bis 20 | Normale | Länge 1 (alle), fast waagrecht (y höchstens 0,26), Vorzeichen uneinheitlich |
| 21 | Zahl | 56 bis 7.261, offen |
| 22 bis 27 | Kante 0, Kante 1 | zwei Punkte, in gno/boilarea die Enden der Schwelle, sonst offen |
| 28 bis 30 | Normale | offen |

Vermutet (Bilder `nav-gno-boilarea-boden.png`, `nav-gno-boilintr-ankunft.png`, `nav-chains-chain-ankunft.png`): B liegt an oder hinter der Türfläche, C im Raum. Eine Figur, die durch Ausgang n hereinkommt, erscheint bei B und läuft nach C (`find_arrival`). Wie das Original Ankunft und Abgang wirklich ablaufen lässt, ist offen.

### Gebietstabelle levels.sct

Skript 0 von `levels/levels.sct` weist die Adresse einer Datentabelle einer Spielvariable zu (silver-sct: `level_scene_names_pp`). Die Tabelle hat je Gebiet 4 Wörter (Zeiger auf den Namen, Zeiger auf die Raumtabelle, 0, 0), die Raumtabelle je Raum 16 Wörter (Zeiger auf den Namen, 15 Wörter), beide mit 0 abgeschlossen. Belegt (Test `navigation_levels_table`): 13 Gebiete ATRO, CHAINS, DEADGATE, GNO, RAIN, VERDANTE, WINTER, MONAREA, HAVEN, SPIRES, PALACE, LMETALON, OUTRO, zusammen 397 Räume, Reihenfolge wie silver-sct `levels.md`; Ordnername = Name in Kleinbuchstaben. 131 Tabellenräume haben keinen Ordner (vermutet: gestrichene Räume), 14 Ordner stehen nicht in der Tabelle (Varianten wie gno/entoute2, gno/screen6a, rain/scaledn1, verdante/docksid3). Die 15 Wörter je Raum (meist 0, 1, 0, ...) sind offen.

## Skriptkoordinaten

Feste Ziele in den Raumskripten sind Weltkoordinaten der Raumgeometrie (Test `navigation_script_points`): von 278 festen Punkten aus `char_walk_to` (24) und `create_waypoint` (8) in 48 Räumen liegen 231 auf einem Boden (Höhe auf 30 Einheiten genau), 246 höchstens 100 Einheiten daneben. Der Rest stammt fast ganz aus verdante/dockside (1.000 bis 2.100 Einheiten über dem Boden, vermutet Flugwege). Beispiel: gno/boilarea `char_walk_to(..., -758, -481, 1401)`, der Boden dort liegt auf y = -481.

## Raumliste (Nebenbefund aus docs/module-room.md behoben)

308 PAK liegen in 280 Raumordnern, 26 Ordner haben mehrere (rep1.pak, verdante/dockside auch rep2 und rep3), rain/scaledn1 hat nur `rep1.pak` (bytegleich mit rain/scaledwn/rep1.pak). `list_rooms` liefert jetzt jeden Ordner einmal, `GameData::room_pak` nimmt bei fehlendem `<raum>.pak` das erste PAK des Ordners, `GameData::room_paks` listet alle (Test `navigation_room_list`). Welcher Zustand eines Raums wann gilt, ist offen (vermutet: Skripte schalten um).

## Navigation (eigenes Verfahren)

- Böden werden in der Draufsicht (x, z) per Ohrenschneiden in Dreiecke zerlegt, weil manche nicht konvex sind (chains/arches Boden 54 um die Wendeltreppe: ohne Zerlegung verließen 392 von 2.562 Wegen den Korridor). Nachbarn: gemeinsame Diagonalen im Boden, Übergänge und Stufen zwischen Böden.
- Wegsuche: zuerst die gerade Linie von Dreieck zu Dreieck; liegt sie nicht durchgehend auf Böden, A* über die Dreiecke (Lage = Mitte der Eintrittskante). Der A*-Weg über Kantenmitten machte in palace/s_throne auf freiem Boden Bögen, David und Nemesis liefen aneinander vorbei. Danach Trichterverfahren auf den Kanten in der Draufsicht. Höhe der Ecken aus der Bodenebene, an Stufen der höhere Boden. Start und Ziel werden auf den Boden gestellt (`NavMesh::ground`: Boden darunter mit der nächsten Höhe, sonst der nächste Bodenpunkt). Test: 12.007 Wege (je Raum das weiteste Paar und bis zu 40 Zufallspaare im größten Gebiet) gefunden, jede Strecke liegt in der Draufsicht auf Böden des Korridors.
- Mausstrahl: Umkehrung der Projektion aus `docs/module-room.md` (`camera_ray`), Schnitt mit allen Böden, nächster Treffer. Nur Böden zählen: unter Möbeln und Maschinen sind die Böden ausgespart, ein Klick dort trifft nichts (gno/boilarea Bildmitte = Kessel). Test: jeder Treffer projiziert auf seinen Pixel zurück; der Strahl durch den Pixel jeder sichtbaren Bodenmitte trifft einen Boden, nicht weiter hinten (17.804 von 17.804, alle 308 Räume); die Bildmitte trifft in 125 von 308 Räumen einen Boden.
- Was fehlt: Kollision mit Figuren, Verdeckung des Klicks durch Vordergrund (ein Klick auf eine Wand vor einem Boden trifft den Boden dahinter), Laufgeschwindigkeit und Animation (Integration mit Meilenstein 3).

## Ansicht

`silver.exe -room gebiet/raum -nav [-nav-path x,y] [-nav-exit n] [-scroll x,y]`: Hintergrund, Böden halbdurchsichtig (Tönung je Gebiet), Bodenränder dunkelgrün, Übergänge hellblau, Randkanten rot, Stufen orange, Türflächen violett, Laufziel der Ausgänge weiß, Türsatzpunkte A rot, B blau, C grün, Kante 0 bis 1 türkis; Weg gelb mit Ecken orange, Start weiß-schwarz, Ziel gelb-rot, Ankunft als weiße Linie von B nach C. Maus links: Weg zum Klickpunkt (auf einer Türfläche: zum Ausgang), rechts: neuer Start; Enter: Raumwechsel durch den angeklickten Ausgang; Pfeile scrollen, Tab blendet die Laufdaten aus. `-nav-path` klickt beim Start auf einen Bildschirmpunkt, `-nav-exit n` wechselt beim Start durch Ausgang n. Ausgänge, Klick, Weg und Raumwechsel stehen in `silver.log`.

Bilder (Bilderordner, Entwicklungsrechner, 02.12.2026):

- `nav-gno-boilarea-boden.png`: Böden auf dem Sims um den Kessel, drei Türflächen (links screen1, Mitte boilintr, rechts goingdwn).
- `nav-gno-boilarea-weg.png`: Weg vom Startpunkt (Ankunft durch Ausgang 1) zum Klick (120, 250) um den Fuß der Rampe.
- `nav-gno-boilintr-ankunft.png`: Raumwechsel boilarea Ausgang 1 nach boilintr Ausgang 0, Ankunft von B nach C.
- `nav-chains-bigroom7-stufen.png`: Treppen als Folge von Böden mit Stufen.
- `nav-chains-bigroom7-weg-treppen.png`: Weg über mehrere Treppen (62 Böden, Ausschnitt 320,240).
- `nav-chains-arches-weg.png`: Weg an den Säulenlöchern vorbei; die Wendeltreppe ist eine Türfläche nach bigroom1.
- `nav-chains-wozroom-scroll-weg.png`: gescrollter Raum (960 x 1280, Ausschnitt 160,400), Weg von der Brücke die Treppe hinab.
- `nav-chains-chain-ankunft.png`: Raumwechsel chains/bigroom7 Ausgang 0 nach chains/chain Ausgang 0.

## Schnittstelle für andere Bausteine

```cpp
#include "world/room_walk.h"   // RoomWalkData parse_room_walk(const RoomGeometry&)
#include "world/navigation.h"  // NavMesh, camera_ray, pick_floor
#include "world/exits.h"       // LevelTable, load_level_table, room_exits, find_arrival

RoomWalkData walk = parse_room_walk(room_data.geometry);
NavMesh mesh(room_data.geometry, walk);
FloorHit hit = pick_floor(mesh, projection, maus_x, maus_y, scroll_x, scroll_y);  // Klick auf den Boden
NavPath path = mesh.find_path(figur_pos, hit.point);                              // Weg (Punkte, Länge)
Vec3 boden; mesh.ground(figur_pos, boden);                                        // Figur auf den Boden stellen
float y = mesh.height_at(boden_nr, x, z);                                         // Bodenhöhe
LevelTable levels = load_level_table(game_data);
std::vector<RoomExit> exits = room_exits(room_data.geometry, walk, levels);        // Ziel je Ausgang
Arrival a; find_arrival(ziel_walk, exit.target_exit, a);                           // Ankunft B -> C im Zielraum
```

## Offene Punkte

- Knotensätze nach den Stufen, E-Sätze, Raster, Dreiecksliste, Merker der Übergänge, Art der Randkanten.
- Rolle der Türsatzfelder außer B, C und Mitte; Ablauf von Abgang und Ankunft im Original.
- Bedeutung von `set_scene_overwrite_act` und der 15 Wörter je Raum in levels.sct; wann rep1.pak (rep2, rep3) gilt.
- 21 Ausgänge, deren Zielnummer im Zielraum fehlt, und 50, die nicht zurückführen (vermutet: Einbahn-Ausgänge oder Skriptsteuerung).
