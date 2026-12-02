# Modul Raumdaten: Abschnitte 3 bis 6 der Raumarchive

Stand 02.12.2026, GOG-Fassung 1.23 deutsch, alle 308 PAK unter `silver/levels/`. Eigene Deutung, silvie kennt diese Abschnitte nicht (nennt sie nur `out_0`, `out_1`, `out_2_hdr`, `out_2`). Code: `engine/assets/room_data.h/.cpp`, Ansicht `app/room_overlay.h/.cpp`, Test `tests/test_room_data.cpp`.

"Belegt" heißt: an allen 308 PAK geprüft und im Test festgehalten, oder am Bild gegengeprüft (Bilder unten). "Vermutet" heißt: Deutung ohne Gegenprobe. Vorgehen: alle PAK entpackt, Abschnitte statistisch über alle Räume verglichen, Hypothesen als Bild geprüft (Tiefenbild aus Abschnitt 3 neben dem Hintergrund, Geometrie aus Abschnitt 4 mit der Kamera aus Abschnitt 5 auf den Hintergrund projiziert, Tiefenpuffer der Geometrie gegen die Tiefen aus Abschnitt 3).

## Überblick

| Nr | Inhalt | Stand |
|---|---|---|
| 3 | Verdeckung: je Kachel 32 x 32 Tiefenlagen mit 1-Bit-Masken | belegt (Aufbau, Schachtelung, Tiefe = Kameratiefe) |
| 4 | 3D-Geometrie des Raums: Ecken, Flächen, Raster, Laufnetz | belegt (Ecken, Flächen, Indexliste, Blockgrößen), Rest offen |
| 5 | Kamera des vorgerenderten Hintergrunds | belegt (Projektion am Bild) |
| 6 | Farbwürfel 64 x 64 x 64 auf die Raumpalette | belegt (alle 262.144 Einträge in allen 308 Räumen) |

## Abschnitt 3: Verdeckung

Aufbau (u32, little-endian):

| Teil | Inhalt |
|---|---|
| Kopf | Kacheln x, Kacheln y, 32 (Kachelgröße), 256, 0, 0, 0, Zahl k der Zusatzsätze |
| k Zusatzsätze | je 5 x u32: Versatz des ersten Kachelsatzes, Kachel x, Kachel y, Breite, Höhe |
| Tabelle | Größe in Byte, dann je Kachel ein Versatz in den Kachelbereich: erst alle Raumkacheln zeilenweise, dann die Kacheln der Zusatzsätze |
| Kachelbereich | Größe in Byte, je Kachel: Lagenzahl n, dann n x (Tiefe s32 als 16.16, Versatz in den Maskenbereich) |
| Maskenbereich | Größe in Byte, dann die Masken: u16 x, u16 y (linke obere Ecke der Kachel in Pixeln), 32 Zeilen aus s8-Läufen (negativ: so viele Pixel frei, positiv: so viele gesetzt, Summe je Zeile 32) |

Belegt (Test `room_data_all`):

- Kachelraster = Hintergrundgröße / 32 aufgerundet, Kachelsätze lückenlos, x/y jeder Maske passt zu ihrer Kachel, alle Zeilen summieren auf 32 (1.152.623 Masken).
- Die Masken einer Kachel sind von fern nach nah ineinander enthalten: jedes in Lage j gesetzte Pixel ist auch in Lage j+1 gesetzt (alle 1.013.110 Lagenpaare der Raumkacheln). Damit heißt "gesetzt": der Hintergrund liegt an diesem Pixel hinter der Tiefe der Lage. Eine Figur in dieser Tiefe ist dort sichtbar, an freien Pixeln verdeckt sie der Hintergrund.
- Die Tiefe ist die Kameratiefe (Abstand entlang der Blickrichtung) mit der Kamera aus Abschnitt 5: Bodenecken aus Abschnitt 4, projiziert, treffen die Tiefe aus Abschnitt 3 am selben Pixel zu 33 % auf 48 Einheiten genau, mit gespiegeltem Bild nur zu 10 % (der Rest liegt an Kanten, wo die Ecke selbst verdeckt ist). Für gno/boilarea liegt der Median der Abweichung zwischen Tiefenpuffer der Geometrie und Abschnitt 3 bei 47 Einheiten; als euklidischer Abstand gerechnet passt es deutlich schlechter (Stichprobe 6 Räume: 7 % statt 43 %).
- Die Zeilen sind zeilenweise (nicht spaltenweise) zu lesen: das Tiefenbild zeigt so den Raum, spaltenweise zerfällt es.
- Lagenabstand meist ab 32 Einheiten (Tiefe in Achteln: kleinster häufiger Schritt 256), die unteren 13 Bit jeder Tiefe sind 0.
- Viertes Kopffeld immer 256, Felder 5 bis 7 immer 0. 7 Räume haben gar keine Lagen, 28.619 von 137.991 Kacheln (mit Zusatzsätzen) sind leer.
- Zusatzsätze in 12 Räumen (chains/wozroom, gno/courtyrd 19 Sätze, gno/entouter, palace/s_circle 45, s_gates, s_room_2, rain/adesew10, scaledwn 3, tunlpas, verdante/firetree, winter/cliffsa, icecave4). Der erste Wert eines Satzes ist genau der Tabelleneintrag seiner ersten Kachel.
- Zwischen zwei Masken liegen 8 Byte, deren Inhalt nach Speicherresten aussieht (`0x3b9aca01` = 1.000.000.001, Laufbytes `e0 e0 e0 e0`).

Vermutet:

- Die Lagen sind nur dort angelegt, wo Figuren stehen können: Kacheln mitten auf freiem Boden haben keine Lagen (gno/boilarea Zeile 10), denn Boden vor den Füßen verdeckt eine stehende Figur nie.
- Regel für eine Figur in Tiefe z (`RoomOcclusion::hides`): Lage mit der kleinsten Tiefe >= z nehmen, ist das Pixel dort frei, verdeckt der Hintergrund; liegt z hinter allen Lagen, gilt die fernste; Kachel ohne Lagen verdeckt nie. Die Wahl der Nachbarlage ist ungeprüft (Fehler höchstens eine Lage).
- Zusatzsätze: Ersatzkacheln je Bild einer Raumanimation (gno/courtyrd hat eine `courtyrd.smk` im Raumordner, palace/s_circle keine; Bildzahl und Lage nicht gegengeprüft).
- In 5 Räumen (rain/aftastep, aftsquar, aftsroad, ritearch, winter/bridges) laufen die Tiefen über 32767 bzw. unter 0; als 16.16 in 32 Bit gerechnet ist das ein Überlauf. Der Leser vergleicht deshalb als Differenz. In lmetalon/boar sind die Tiefen der Kacheln 560 bis 599 ungeordnet (offen).

## Abschnitt 4: Geometrie

Folge von Blöcken; die Größen ergeben sich aus den Zählern (belegt: der Leser kommt in allen 308 Räumen genau bei den Ecken an, Indexliste und Eckenzahlen der Flächen stimmen überein).

| Lage | Inhalt |
|---|---|
| 0x000 | Hülle f32[6]: x min, x max, y min, y max, z min, z max |
| 0x018 | Zahl A, Zeiger, Flächenzahl, Zeiger, Zahl K, dann K Sätze (z. B. gno/boilarea: 3 Sätze mit Punkten und Achsennormalen, Inhalt offen), Nullen bis 0x430 |
| 0x430 | Eckenzahl, Zeiger, Zahl D, Zeiger, Zahl E, Zeiger, 512, Rasterzellen 2D, Rasterzellen 3D (= nx ny nz), nx, ny, nz, 2 Zeiger, Listenlänge L |
| 0x46c | Raster: A x 8 Byte, L x u16, Rasterzellen-3D x u16, beide Listen auf 4 Byte aufgefüllt (Größe belegt, Inhalt offen) |
| | Indexliste: u32 n, n x u16 Eckindex, Flächen nacheinander, auf 4 aufgefüllt |
| | Dreiecksliste: u32 n = 3 x (Indizes - 2 x Flächen), n x 4 Byte (je Dreiecksecke zwei u16, Inhalt offen) |
| | Flächen: je 48 Byte: 2 Zeiger, Hülle f32[6], Ebenenabstand f32, Flags u32, u32 ?, u16 Eckenzahl, u16 Gruppe |
| | Block: u32 n, n x 12 Byte (Inhalt offen, sieht nach Tripeln mit großem dritten Wert aus) |
| | Ecken: Eckenzahl x f32[3] |
| | Rest: Ebenennormalen je Gruppe, E Sätze, Laufdaten (Böden, Übergänge, Randkanten, Stufen), Knotensätze; gedeutet in `docs/module-navigation.md`, ebenso die K Türsätze bei 0x30 und die Türflächen (Flag 3) |

Belegt:

- Koordinaten: y ist oben (Bodenflächen sind waagrecht in y, die Kamera schaut von oben).
- Die Hülle jeder Fläche ist Minimum/Maximum ihrer Ecken (alle Nicht-Bodenflächen bis auf 3 auf 1 Einheit genau); bei Achsenebenen ist der Ebenenabstand der Betrag der Koordinate (gno/boilarea Flächen 0 bis 5: Raumhülle).
- Eckenzahl bei 0x430: alle Indizes liegen darunter, in 304 Räumen ist sie genau größter Index + 1.
- Bodenflächen: Low-Byte der Flags = 1 (18.685 von 340.492 Flächen). 17.908 sind waagrecht (|ny| > 0,999), nur 4 sind steiler als 60 Grad. Ihre Hüllen sind gerundet (weichen bis 10,9 ab), wie nachträglich gesetzt.
- Gruppe (oberes u16 im letzten Flächenwort): größte Gruppe + 1 = Zahl D in allen 308 Räumen.
- Die Zeiger sind Speicheradressen des Programms, das die Datei schrieb (0x55xxxx bis 0x62xxxx), ohne Bedeutung für die Engine. Die ersten 12 Byte des ersten Flächensatzes sind nicht verwendbar, die Flächen beginnen mit den Zeigern.
- Projiziert mit der Kamera aus Abschnitt 5 liegen die Flächen auf Boden, Wänden und Gegenständen des Hintergrunds (Bilder unten), auch in gescrollten Ausschnitten großer Räume.

Vermutet / offen:

- Bodenflächen sind die begehbaren Flächen (am Bild bestätigt, `docs/module-navigation.md`). Die Gruppe ist der Index der Ebene (belegt dort).
- Raster nx x ny x nz über der Hülle: Suchhilfe für Flächen (Kollision, Mausstrahl). Zahl A und der Inhalt des Rasters sind noch nicht gedeutet.

## Abschnitt 5: Kamera

28 x f32, nur die ersten 11 belegt (Felder 11 bis 27 in allen 308 Räumen 0):

| Feld | Inhalt | Beispiel gno/boilarea |
|---|---|---|
| 0 | Brennweite in mm | 38,28 |
| 1 bis 3 | Auge x, y, z | -2915, 760, 3156 |
| 4 bis 6 | Ziel x, y, z | -892, -253, 783 |
| 7 | Rollwinkel in Grad (256 Räume 0, deadgate/telecave -80) | 0 |
| 8, 9 | meist 0 und 1000, sonst Werte wie 4150 und 6943 | 4150, 6943 |
| 10 | Filmbreite in mm (42,1 bis 44,9) | 43,57 |

Projektion (belegt, `make_projection`): Blick = normiert(Ziel - Auge), rechts = Blick x (0, 1, 0), oben = rechts x Blick, dann um den Rollwinkel gedreht. Bildpunkt x = Mitte - f * (q . rechts) / z, y = Mitte - f * (q . oben) / z mit q = Punkt - Auge, z = q . Blick, f = Hintergrundbreite x Brennweite / Filmbreite, Mitte = Mitte des ganzen Hintergrunds (auch bei Räumen bis 1664 Pixel Breite). Das Minus bei x heißt: das Bild ist gegenüber einem rechtshändigen Ansatz gespiegelt.

Belege: Drahtgitter auf gno/boilarea, atro/atro10, chains/wozroom (gescrollt), palace/s_circle; deadgate/telecave mit Rollwinkel -80 passt nur mit diesem Vorzeichen (Gegenprobe mit +80 liegt quer). Der Brennweitenfaktor wurde unabhängig gesucht (Tiefenpuffer gegen Abschnitt 3, gno/boilarea: bestes f = 565, Formel ergibt 562,4), Bildmitte ohne Versatz. Die Formeln Breite x Brennweite / 36 (Kleinbild) oder Feld 10 als Bildwinkel passen deutlich schlechter.

Vermutet: Felder 8 und 9 sind der Umgebungsbereich (nah/fern) der Kamera aus 3D Studio (Vorgabe 0 und 1000), ohne Bedeutung für die Engine. Die Werte (Brennweite, Filmbreite, Ziel) deuten auf 3D Studio als Renderer.

## Abschnitt 6: Farbwürfel

262.144 Byte = 64 x 64 x 64. Eintrag [r/4][g/4][b/4] (r am langsamsten) ist der Index der Raumpalette (Abschnitt 1), deren Farbe der Zellmitte (4i+2, 4j+2, 4k+2) euklidisch am nächsten liegt. Belegt in allen 308 Räumen für alle 262.144 Zellen (Analyse); der Test prüft jede 509. Zelle. Die alte Vermutung "4 x 256 x 256 Licht- oder Mischtabelle" ist damit widerlegt.

Vermutet: Damit bringt das Spiel gerechnete Farben (beleuchtete Figurentexturen, Mischungen) auf die 8-Bit-Palette des Raums (Meilenstein 3).

## Ansicht

`silver.exe -room gebiet/raum -overlay [-scroll x,y]`: Hintergrund, darüber die Tiefe aus Abschnitt 3 als Färbung (nah rot, fern blau, violett = vor allen Lagen der Kachel, graue Linien = Kacheln mit Lagen) und das Drahtgitter aus Abschnitt 4 (Boden grün, Rest gelb). Pfeiltasten verschieben den Ausschnitt großer Räume, Tab schaltet die Überlagerung weiter (aus, Geometrie, Verdeckung, beides).

Bilder (Bilderordner, Entwicklungsrechner, 02.12.2026): `m2-overlay-gno-boilarea.png` mit `m2-ohne-overlay-gno-boilarea.png`, `m2-overlay-atro-atro10-mitte.png` (1280x960, Ausschnitt 320,240), `m2-overlay-chains-wozroom-scroll.png` mit `m2-ohne-overlay-chains-wozroom-scroll.png` (960x1280, Ausschnitt 160,400), `m2-overlay-deadgate-telecave-roll.png` mit `m2-ohne-overlay-deadgate-telecave.png` (Rollwinkel -80), `m2-overlay-palace-s_circle.png`.

## Offene Punkte

- Abschnitt 4: Inhalt von Raster, Dreiecksliste und Block nach den Flächen. Laufdaten, Türsätze und Ebenen: `docs/module-navigation.md` (dort auch, was davon offen ist).
- Abschnitt 3: Wahl der Nachbarlage in `hides` gegen das Original prüfen, sobald Figuren stehen (Meilenstein 3); Bedeutung des Kopfwerts 256; lmetalon/boar Kacheln 560 bis 599.
- Zusatzsätze der Verdeckung mit den Raumanimationen (SMK, Meilenstein 7) verbinden.
- Nebenbefund außerhalb dieses Moduls (behoben, `docs/module-navigation.md`): `list_rooms` liefert jeden Raumordner einmal, `GameData::room_pak` nimmt bei fehlendem `<raum>.pak` das erste PAK des Ordners (`rain/scaledn1` hat nur `rep1.pak`). Wann `rep1.pak` als zweiter Zustand eines Raums gilt, ist offen.
