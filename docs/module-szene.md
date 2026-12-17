# Modul Szene: Figuren im Raum (Meilenstein 3)

Stand 02.12.2026, GOG-Fassung 1.23 deutsch. Grundlage sind die Raumdaten (`docs/module-room.md`: Kamera aus Abschnitt 5, Verdeckung aus Abschnitt 3, Geometrie aus Abschnitt 4, Farbwürfel aus Abschnitt 6) und die Figuren (`docs/module-figuren.md`: CHR, Skelett, ANM). "Belegt" heißt: der Test `tests/test_room_scene.cpp` prüft es bei jedem Bau. "Am Bild" heißt: am Bildschirmfoto beurteilt (Bilderordner, Liste unten), ohne Gegenprobe gegen das Original. "Vermutet" heißt: Deutung ohne Gegenprobe.

## Code und Schnittstelle

| Ort | Inhalt |
|---|---|
| `engine/scene/room_scene.h/.cpp` | `RoomScene`: Hintergrund mit Ausschnitt, Schatten, Figuren mit Raumkamera und Verdeckung; Bodenflächen |
| `engine/core/vec3.h` | `Vec3` mit `+`, `-`, `*`; vorher gab es zwei gleichnamige `Vec3` in `assets/room_data.h` und `gfx/math3d.h`, die sich in einer Übersetzungseinheit nicht vertrugen. Beide Header binden jetzt diese Datei ein |
| `app/room_scene_view.h/.cpp` | Ansicht in silver.exe (`-actor`) |
| `tests/test_room_scene.cpp` | Projektion, Verdeckung, Bodenflächen, `shadow.spr`, Figurenfarben, David in 20 Räumen |

Für andere Bausteine (Laufen, Kampf, Skripte):

```cpp
#include "scene/room_scene.h"
RoomScene scene(pak, room_data);              // pak und room_data müssen leben
scene.set_shadow(make_shadow_blob(decode_sprite(shadow_sheet, 0).image, 0));
SceneActor a;                                 // je Figur
a.model = &model;                             // CHR
a.pose = model_anim_pose(model, sample_animation(anim, model.nodes.size(), frame));
a.position = {x, y, z};                       // Fußpunkt in Raumkoordinaten (y aus floor_height_at)
a.yaw_deg = 90;                               // 0 = Blick nach +z des Raums, 90 = nach +x
a.attachments.push_back({&sword, 39, Mat4()});// Modell am Knoten 39 (Davids rechte Hand)
SceneStats st = scene.draw(screen, scroll_x, scroll_y, {a});
```

Weitere Funktionen: `RoomScene::project` (Weltpunkt nach Hintergrundpixel und Kameratiefe), `visible` (Verdeckungsabfrage für ein Pixel in einer Tiefe), `world_to_camera`, `actor_to_world`, `default_position`; frei: `floor_height_at`, `largest_floor_center`, `floor_area`. `SceneOptions` schaltet Verdeckung und Schatten ab und setzt die Schattenstärke.

Aufruf: `silver.exe -data <spiel> -room gno/boilarea -actor chars/david/david.chr[:anim[:x,z[:grad[:waffe[@knoten]]]]]`, mehrfach möglich. `anim` ist ein Pfad unter `silver/` oder nur ein Dateiname (erst im Ordner des CHR, dann in `chars/anims`). Ohne Lage steht die Figur am Standplatz ohne Angabe (unten). Die Höhe kommt immer aus der Bodenfläche unter (x, z). Ohne `-scroll` legt die Ansicht den Ausschnitt auf die erste Figur. Pfeile scrollen, Tab schaltet die Verdeckung aus und an. Die Fortbewegung in Knoten 0 wird wie in `-model` abgeschaltet, die Figur bleibt am Platz. Beispiel: `-actor chars/david/david.chr:stdstill.anm:-939,1068:0:chars/daveswrd/daveswrd.chr`.

## Projektion der Figuren (belegt)

Die Figuren laufen durch denselben Rasterer wie in der Figurenansicht (`gfx/rasterizer`), nur mit der Raumkamera: Kameraraum x = -(q · rechts), y = q · oben, z = q · Blick mit q = Punkt - Auge, Brennweite in Pixeln wie in `make_projection` (Breite x Brennweite / Filmbreite), Bildmitte = Mitte des ganzen Hintergrunds minus Ausschnitt. Das Minus bei x ist die Spiegelung aus Abschnitt 5. z ist damit genau die Kameratiefe, mit der Abschnitt 3 seine Lagen angibt.

Test: künstliche Kamera, Punkt (100, 50, 0) landet auf Pixel 384, 208 (von Hand gerechnet), auch über den Rasterer (Schwerpunkt der gezeichneten Pixel auf 0,6 Pixel). In gno/boilarea liefern alle 108 Bodenecken im Bild über den Kameraraum dasselbe Pixel wie `project()` (größte Abweichung 0,0001 Pixel), Stichproben über den Rasterer treffen auf 0,6 Pixel; ebenso in chains/wozroom (960 x 1280) mit Ausschnitt. Der Fußpunkt `position` aus dem Raumskript (-939, -481, 1068) landet auf Pixel 293, 293 in Tiefe 3114.

## Maßstab und Lage

Belegt:

- Raum und Figur haben dieselben Einheiten. Die Lagen im Raumskript `boilarea.sct` (Datenvariablen `position`, `init_position`, `init_position2`, `tele_position`; Werte wie in silver-sct `out/boilarea.tsct`) haben y = -480 und -481, und die Bodenfläche darunter liegt bei allen vier auf -481 (Test `scene_floor`). Die Skripte stellen Figuren also unmittelbar in Raumkoordinaten auf den Boden; ein Maßstabsfaktor zwischen CHR und Raum wäre dort sichtbar.
- `floor_height_at` findet jede Bodenfläche über ihren Schwerpunkt wieder, auch wo Flächen übereinander liegen (Treppe in chains/wozroom: Stufen zu 25 Einheiten, 76 von 76 Flächen; gno/boilarea 23 von 23).

Am Bild (Maßstab 1, David 231 Einheiten): David ist je nach Raum und Tiefe 8 bis 102 Pixel hoch (Test `scene_rooms`, Bilder). In chains/moss steht er vor einer Rundbogentür, die etwa anderthalbmal so hoch ist wie er, hinter einem Tisch, der ihm bis zur Brust reicht (der Tisch steht näher an der Kamera), und neben Blumentöpfen; in atro/atro10 steht er im blauen Kreis auf dem Boden, dessen Durchmesser gut seiner Größe entspricht; in gno/boilarea passt er zu Treppe, Kisten und Bodenplatten. Die Füße stehen in allen Bildern auf dem Boden, keine Figur schwebt oder sinkt ein. Größe und Lage halte ich damit für richtig; eine Gegenprobe gegen ein Bild des Originals fehlt.

Vermutet (abgeleitet): Die Figur wird beim Einsetzen in den Raum an der x-Achse gespiegelt (`actor_to_world`: Verschiebung x Drehung um y x Spiegelung x). Begründung: Die CHR stehen gegenüber den Quellnetzen aus 3D Studio in einer echten Drehung (Fuß `LFoot` bei x = +12 in `.as` und CHR, `docs/module-figuren.md`), die Raumkoordinaten dagegen sind gegenüber dem gerenderten Bild gespiegelt (Abschnitt 5). Ohne Spiegelung erschiene jede Figur seitenverkehrt, David hielte das Schwert links. Mit ihr liegt die rechte Hand (Knoten 22 bei x = -30, an ihr Knoten 39) im Bild dort, wo eine rechte Hand liegen muss (am Bild: David von vorn, Schwert im Bild links, `szene-palace-s_throne-zoom`). Welche Achse gespiegelt wird, ist gleichwertig bis auf die Zählung der Blickrichtung.

Offen: Bezug der Blickrichtung zu den Skripten. `create_char` nennt eine Richtung in Grad (silver-sct: `face_direction_radius_counter_clockwise`, in boilarea 90 und 340), Nullrichtung und Drehsinn sind nicht abgeglichen. Hier gilt: 0 = Blick nach +z des Raums, 90 = nach +x.

### Standplatz ohne Angabe

`largest_floor_center` (Mitte der größten Bodenfläche) liegt oft außerhalb des Bildes oder hinter der Kamera (gno/boilarea: Bodenstreifen am oberen Bildrand, rain/aftsquar: Tiefe -15). `RoomScene::default_position` nimmt deshalb die größte Bodenfläche, deren Mitte im Bild liegt und an Fuß und Kopfhöhe nicht verdeckt ist, sonst `largest_floor_center`. In 20 über die Raumliste verteilten Räumen ist David damit überall zu sehen (Test).

Beobachtet: Bodenflächen reichen auch unter Gegenstände. In gno/boilarea liegt der Startplatz von `nimp` (`init_position`, -740, -480, 775) auf einer Bodenfläche, ist aber vom Kessel ganz verdeckt (404 von 404 Pixeln, Test); vermutlich kriechen die Wichte dort aus dem Kessel (Skript ungeprüft). Ob Bodenfläche gleich begehbar heißt, bleibt offen (`docs/module-room.md`).

## Verdeckung

Jedes Figurenpixel wird mit seiner eigenen Kameratiefe gegen die Lagen der Kachel geprüft (`RoomScene::visible`), nach dem Z-Puffer der Figuren untereinander. Regel:

1. Kachel ohne Lagen oder Pixel außerhalb des Hintergrunds: sichtbar (wie `RoomOcclusion::hides`).
2. Liegt die Figur vor allen Lagen der Kachel (Tiefe kleiner als die nächste Lage): sichtbar. Das ist neu gegenüber `hides`.
3. Sonst die Regel aus `hides`: Lage mit der kleinsten Tiefe >= Figurentiefe, sonst die fernste; Pixel dort frei heißt verdeckt.
4. Lücke (5.12.2026, Karte #3363): Sagt die gewählte Lage "Hintergrund näher", die nächstnähere Lage aber "Hintergrund ferner", liegt der Hintergrund irgendwo zwischen beiden, und die Lagen sagen nicht, ob vor oder hinter der Figur. Dann entscheidet der Boden aus Abschnitt 4: `RoomScene` zeichnet beim Anlegen alle Bodenflächen mit der Raumkamera in einen Tiefenpuffer (`geometry_depth`). Fällt die Bodentiefe an diesem Pixel selbst in die Lücke (mit 48 Einheiten Spiel), ist der Boden dort der Hintergrund, und die Figur bleibt sichtbar, solange der Boden höchstens 48 Einheiten vor ihr liegt. Sonst bleibt es bei Punkt 3. Nur Böden, weil die übrigen Flächen teils unsichtbare Körper sind (davhouse: vor der Haustür eine Fläche in Tiefe 4.548, der Boden liegt bei 8.800).

Befund zu Punkt 4: In verdante/davhouse vor der Haustür hat die Kachel Lagen bei 8.975, 8.942 und erst wieder bei 7.983. David steht auf den Steinplatten bei 8.821, also in der Lücke von 959 Einheiten, und verlor dort Füße und Unterschenkel an die Platten (beim Spielen gesehen, 5.12.2026). Ein fester Vorhalt der Figurentiefe hilft nicht: Erst ab 600 bis 1.000 Einheiten verschwindet die Verdeckung, dann sähe man Figuren durch echte Hindernisse. Mit Punkt 4: drei Davids an der Tür (Ansicht `-room verdante/davhouse -actor chars/david/david.chr:stdstill.anm:1787,-5950` und zwei weitere, `-scroll 360,0`) 3 statt 30 von 1.660 Pixeln verdeckt; im Test `scene_occlusion` in Ruhehaltung 9 von 1.889, mit der alten Regel 47. Über alle Räume (Bodenmitten, senkrechte Linien 10 bis 200 Einheiten hoch, 327.441 Proben) werden 0,75 % neu sichtbar und keine neu verdeckt; am Bild geprüft in gno/goingdwn und gno/gnostair (David vorher am Bodenrand angeschnitten, jetzt ganz) und deadgate/telecave (Rand). Vermutet: Der Kachelgenerator des Originals legt Lagen nur an Kanten der Verdeckung an, nicht auf durchgehendem Boden.

Belegt (Test `scene_occlusion`): künstliche Kachel mit Säule zwischen zwei Lagen verdeckt nur dahinter; David hinter dem Kessel ganz verdeckt, auf freiem Boden (Skriptlage `position`) 0 von 499 Pixeln verdeckt; ohne Verdeckung nichts verdeckt.

Am Bild: David hinter dem Tisch in chains/moss ist an der Tischkante sauber abgeschnitten, David hinter dem Blumentopf verliert die Beine an Blüten und Topf (`szene-chains-moss-verdeckt-zoom`).

Begründung für Punkt 2 (Befund an den Daten, Deutung vermutet): Auf offenem Boden beschreiben die Lagen einer Kachel nur die Tiefen des Bodens in dieser Kachel. In palace/s_throne, Spalte 313, wandert der Übergang von nicht gesetzten zu gesetzten Lagen Kachel für Kachel mit dem Boden nach vorn (Zeile 736: zwischen 5641 und 5608, Zeile 792: zwischen 5416 und 5384), und in den untersten Zeilen jeder Kachel (28 bis 31) ist in keiner Lage etwas gesetzt: dort liegt der Boden schon vor der nächsten Lage. Kopf und Rumpf einer Figur, die eine Kachelzeile tiefer steht, liegen vor allen Lagen der Kachel darüber. Mit der Regel aus `hides` allein wurden sie in waagrechten Streifen von 4 bis 5 Pixeln abgeschnitten, genau an diesen Zeilen (am Bild, vor der Änderung). Der Kachelgenerator hat also für Figuren vor allen Lagen keine Maske vorgesehen; sichtbar ist die naheliegende Lesart.

Befund, offen: Die Tiefe des Bodens laut Abschnitt 3 stimmt nicht überall mit der Kameratiefe des Bodens aus Abschnitt 4 überein. In palace/s_throne liegen die Übergänge rund 300 Einheiten (rund 6 %) hinter dem gerechneten Boden, gleichmäßig über mehrere Kacheln. Über 95 Räume (Mitte jeder großen Bodenfläche, Übergang 3 Pixel über dem Fuß) ist der Median der Raummediane +68, in vielen Räumen liegt er innerhalb ±50 (chains/bigroom1 28, gno/libarea1 6, gno/teleroom 27, palace/s_room_2 17), in anderen weit daneben (haven/pondend 2017), dort oft weil die Mitte der Fläche unter einem Gegenstand liegt. Ob die Lagen mit einer anderen Kamera oder einem Versatz erzeugt wurden, ist offen; die Auswertung lief als Erkundung außerhalb des Tests. Punkt 2 macht die Darstellung von solchen Versätzen nach vorn unabhängig.

Offen: Ob das Original je Pixel oder mit einer Tiefe je Figur (Fußpunkt) prüft; Wahl der Nachbarlage innerhalb des Lagenbereichs (Fehler höchstens ein Lagenabstand, meist 32 Einheiten; der Test hält den Grenzfall fest); Zusatzsätze der Verdeckung (Raumanimationen) werden nicht genutzt.

## Farben

Figuren zeichnen mit der Raumpalette. Belegt in `docs/module-figuren.md`: die Indizes 1 bis 119 sind in allen 308 Raumpaletten gleich `fixed.pal`, die Figuren nutzen 99,73 % ihrer Texel und alle Farbflächen in diesem Bereich. Für diese Farben ist es also gleich, ob `fixed.pal` oder die Raumpalette gilt. Für die übrigen 0,27 % Texel (Indizes 120 bis 254) gibt die Raumpalette die Farbe, die ein 8-Bit-Bildschirm mit gesetzter Raumpalette auch zeigen würde (vermutet, das Original ist nicht geprüft).

Der Farbwürfel (Abschnitt 6) wird für die Figuren nicht gebraucht. Gegenprobe (Test `scene_figure_colors`): 2.362 von 2.380 Figurenfarben (20 Räume x 119) kommen über den Würfel unverändert zurück; die Figuren direkt über ihren Index zu zeichnen und über den Würfel zu gehen, ergibt also fast dasselbe. Die Szene nutzt den Würfel für gerechnete Farben: die Abdunklung durch den Schatten wird über den Würfel auf die Raumpalette zurückgeführt, so bleibt jedes Bildpixel eine Farbe der Raumpalette (vermutet als Zweck des Würfels, `docs/module-room.md`).

## Schatten

Belegt (Test `scene_shadow_sprite`): `sprites/shadow.spr` hat ein einziges Bild der Art "roh", 256 x 128, Bezugspunkt links -127, oben -63 (Mitte des Bildes). Es enthält keine Farben, sondern Stufen: nur die Werte 0 und 40 bis 47. Das Bild besteht aus 8 runden Flecken zu 64 x 64 in 4 x 2 Feldern, Mitte von Fleck i = 47 - i, Rand 40; Fleck 0 ist der kräftigste, Fleck 7 einheitlich 40. Mit `fixed.pal` gezeichnet sehen die Flecken braun aus, die Werte sind also nicht als Farben gemeint (vermutet).

Vermutet (eigene Wahl, ohne Gegenprobe): Fleck 0, flach auf den Boden unter dem Fußpunkt gelegt, Durchmesser = Breite der Figur (x-Ausdehnung der Hülle in der aktuellen Lage, David 120), Stufe s = Wert - 39 dunkelt das Hintergrundpixel um 0,5 x s / 8 ab, Ergebnis über den Farbwürfel. Gezeichnet wird je Bildpixel über den Schnitt des Sehstrahls mit der Bodenebene (also perspektivisch richtig als Ellipse). Der Schatten liegt in derselben Tiefe wie der Boden und würde von ihm selbst verdeckt; geprüft wird deshalb 64 Einheiten näher. Wozu die Flecken 1 bis 7 dienen (Höhe über dem Boden, Ausblenden, Größe der Figur), ist offen. Am Bild ist der Schatten in den dunklen Räumen kaum zu sehen, auf dem hellen Boden von palace/s_throne als dunkler Fleck unter den Füßen.

Das Handbuch (S. 5) nennt einen grünen Ring unter der gesteuerten Figur und blaue Ringe unter den übrigen gewählten; gebaut seit der Karte #3561 (`SceneActor::ring_color`, `RoomScene::draw_ring`, Test `scene_selection_ring`): ein dünner Ring auf dem Boden um jede Gruppenfigur, grün beim gesteuerten Helden, blau bei den anderen der Gruppe, 1,2 mal so weit wie der Schatten, gleiche Abbildung auf die Bodenebene und gleiche Verdeckung wie der Schatten, gezeichnet vor den Figuren. Farben (0x40d050, 0x4070f0), Dicke und Weite sind nach der Beschreibung des Originalbilds geschätzt (dunkler Bodenschatten mit dünnem Ring, blau, beim gewählten Helden grün). Offen: der blaue Zielring mit Punkt am Laufziel, den das Originalbild zeigt (an der Exe belegen, wo das Ziel liegt und wann er verschwindet); ob die Ringe auch bei nicht gewählten Gruppenmitgliedern stehen.

Laufziel (#3561): solange der gesteuerte Held einem angeklickten Weg folgt (nicht, wenn ein Skript ihn führt), liegt am Ziel ein blauer Ring mit Punkt (`SceneOptions::target`, Test `scene_selection_ring`). Die Zeichenstelle in der Exe ist nicht gefunden: Größe, Farbe und Zeitpunkt sind vermutet.

## Licht

Nicht belegbar. In den Raumdaten ist keine Lichtquelle erkannt: Abschnitt 5 enthält nur die Kamera (Felder 8 und 9 vermutet Umgebungsbereich), Abschnitt 6 ist der Farbwürfel. Die K Sätze im Kopf von Abschnitt 4 (gno/boilarea 3, chains/wozroom 5) enthalten Punkte knapp über dem Boden (gno/boilarea y -474 bis -479 bei Boden -481), Einheitsvektoren waagrecht (-1, 0, 0) und (1, 0, 0) und eine Länge (124, 79, 136), sehen also nach Kanten oder Schwellen am Boden aus (vermutet: Ausgänge), nicht nach Licht. Die Figuren werden ohne Licht gezeichnet; ihre Schattierung steckt in Farbleitern und Texturen (`docs/module-figuren.md`). Am Bild wirken die Figuren in dunklen Räumen (gno/boilarea, chains/moss) heller als der Hintergrund. Ob das Original die Figuren je Raum abdunkelt oder tönt (etwa über den Farbwürfel), ist offen.

## Waffen

Belegt an der Datei: `chars/daveswrd/daveswrd.chr` hat 4 Netze und 2 Knoten (beide in der Ruhelage im Ursprung), Hülle x -4 bis 4, y -32 bis 32, z -64 bis 176: die Klinge zeigt nach +z, der Griff liegt bei z < 0, die Parierstange quer in y. `chars/targshld/targshld.chr` ist eine flache Scheibe bei x = -10 (64 x 64 in y und z). Ein `daveshld` gibt es nicht.

David hat drei Knoten ohne Netze an den Händen (`docs/module-figuren.md`): 39 und 40 an Knoten 22 (rechter Unterarm, x = -30; links ist +x nach `LFoot`), 41 an Knoten 18 (linker Unterarm). 39 liegt fast auf Knoten 23 (Hand), 40 dieselbe Höhe, 15,7 Einheiten weiter hinten.

Vermutet: Das Schwert hängt an Knoten 39 ohne weiteren Versatz (`SceneAttachment::offset` = Einheitsmatrix). Am Bild folgt es der Hand: in `revslice.an2` holt David aus, schlägt quer und führt die Klinge nach oben (`szene-david-revslice-schwert`); in `stdstill.anm` hält er es waagrecht nach vorn vor dem Körper. Ob das Original einen Versatz oder eine Drehung am Griff kennt, wozu Knoten 40 dient und ob Schilde an Knoten 41 hängen, ist offen; welche Waffe welche Figur trägt, steht vermutlich in den Skripten (`create_char`, Ausrüstung).

## Bilder

Im Bilderordner (`screenshots` in `.local/machine.json`), Entwicklungsrechner, 640 x 480, `-shot-at 1`:

| Datei | Inhalt |
|---|---|
| `szene-gno-boilarea.png` | David mit Schwert (`stdstill.anm`) an der Skriptlage `position`, dahinter ein zweiter David (`walk.anm`, Blick 200 Grad), beide mit Schatten |
| `szene-chains-moss-verdeckt.png`, `szene-chains-moss-verdeckt-zoom.png` | drei Davids: vor der Tür, hinter dem Tisch (Unterkörper verdeckt), hinter dem Blumentopf (Beine verdeckt) |
| `szene-palace-s_throne.png`, `szene-palace-s_throne-zoom.png` | Standplatz ohne Angabe auf der runden Plattform, Schwert in der rechten Hand, Schatten unter den Füßen |
| `szene-atro-atro10.png` | Standplatz ohne Angabe im blauen Kreis (Raum 1280 x 960, Ausschnitt) |
| `szene-haven-h_campbt.png` | David rennt (`run.anm`) auf der Wiese (Raum 1520 x 660) |
| `szene-david-revslice-schwert.png` | vier Bilder aus `revslice.an2` mit Schwert, chains/moss, vergrößert |

## Offen

- Blickrichtung gegen die Gradzahlen der Skripte; Achse der Spiegelung gegen das Original.
- Versatz zwischen Abschnitt 3 und gerechneter Bodentiefe in einigen Räumen (palace/s_throne rund 300); Prüfung je Pixel oder je Figur im Original.
- Schatten: Bedeutung der 8 Flecken, Größe und Stärke; Ringe unter gewählten Figuren.
- Licht und Tönung der Figuren je Raum.
- Waffen: Versatz am Griff, Knoten 40 und 41, Schilde, Zuordnung Figur zu Waffe.
- Bodenflächen unter Gegenständen; Laufnetz (Meilenstein 4).
- Lauf auf dem XP-Testrechner (zurzeit in der Werkstatt).
