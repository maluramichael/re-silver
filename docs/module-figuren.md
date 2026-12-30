# Modul Figuren: Modelle zeichnen und Animationen (Meilenstein 3, Grundlage)

Stand 02.12.2026, GOG-Fassung 1.23 deutsch. "Belegt" heißt wie in `docs/formate.md`: an allen Dateien geprüft, der Test `tests/test_model_anim.cpp` prüft es bei jedem Bau. "Belegt am Bild" heißt: am Bildschirmfoto beurteilt (Bilderordner, Namen unten), ohne Gegenprobe gegen das Original. "Vermutet" heißt: Deutung ohne Gegenprobe. ANM, AN2, AS und S3D liest silvie nicht; alle Befunde dazu sind eigene.

## Code

| Ort | Inhalt |
|---|---|
| `engine/gfx/rasterizer.h/.cpp` | Software-Rasterer: Dreiecke mit Z-Puffer, perspektivisch richtige Textur, Schnitt an der nahen Ebene, Polygone als Fächer |
| `engine/gfx/math3d.h` | Vektor, 4x4-Matrix, Quaternion, Slerp |
| `engine/gfx/model_draw.h/.cpp` | Skelett (Ruhelage, Lage aus Animation), Hüllbox, Zeichnen eines CHR mit Textur und Farbleitern |
| `engine/assets/animation.h/.cpp` | Leser für ANM und AN2, Abtasten einer Animation zu einer Bildnummer |
| `app/model_view.h/.cpp` | Ansicht in silver.exe |
| `tests/test_model_anim.cpp` | Rasterer an synthetischen Flächen, CHR-Deutung und ANM an allen Dateien |

Aufruf: `silver.exe -data <spiel> -model chars/david/david.chr [-anim chars/david/stdstill.anm] [-model-yaw grad]`. Pfeiltasten links/rechts drehen die Figur um die Hochachse, auf/ab neigen. Die Fortbewegung in Knoten 0 (siehe unten) wird in der Ansicht in x und z abgeschaltet, damit die Figur am Platz bleibt.

`engine/assets/model.*` und `docs/formate.md` sind unverändert; im CHR-Leser wurde kein Fehler gefunden.

## Palette der Figuren: fixed.pal

Belegt:

- In allen 308 Raumpaletten (PAK-Abschnitt 1) sind die Indizes 1 bis 119 und 255 gleich `fixed.pal`, die Indizes 0 und 120 bis 254 nicht.
- Die Farbindizes aller Farbflächen in allen 388 CHR liegen in 1 bis 117.
- 2.474.173 von 2.480.880 Texturpixeln (99,73 %) liegen in 1 bis 119. Die übrigen stehen in 24 Dateien (am meisten `oldman.chr` mit 307), vermutlich in Texturteilen, die keine Fläche nutzt (offen).

Damit zeichnen Figuren mit `fixed.pal`, und im Raum ergibt sich dieselbe Farbe, weil jede Raumpalette diesen Teil unverändert enthält. Die Räume nutzen für ihre Hintergründe die Indizes 120 bis 254 (vermutet, aus dem Unterschied).

## CHR für das Zeichnen

Aufbau des Formats: `docs/formate.md` und `engine/assets/model.h`. Hier die Deutung der Felder, die das Zeichnen braucht.

### Skelett und Netze (belegt)

- Knotenlagen (0x7f05) sind Verschiebungen relativ zum Elternknoten. Eltern -1 oder der Knoten selbst (Knoten 0 in `david.chr`) sind Wurzeln.
- Die Netzgruppe i (0x7f06) gehört zu Knoten i. Die Ecken ihrer Netze liegen im Raum dieses Knotens; in der Ruhelage ist ein Knoten nicht gedreht.
- Achsen: y oben, die Figur schaut nach +z. Beleg: David steht in der Ruhelage mit den Füßen genau auf y = 0 und ist 231 Einheiten groß (Test `model_david_rest_pose`), das Gesicht der Textur liegt vorn, die Fußspitzen zeigen nach +z, und `walk.anm` bewegt Knoten 0 nach +z.
- Netzursprung = Mitte der Hüllbox der Ecken bei 11.467 Netzen, bei keinem anders; 64 Netze tragen NaN im Ursprung (und in den Ecken), alle in den Dateien mit unbekanntem Zusatz hinter den Flächen (`docs/formate.md`). Der Ursprung wird zum Zeichnen nicht gebraucht.
- Netzmatrix: 305 Netze nur Nullen, die übrigen enthalten Speicherreste (winzige oder riesige Zahlen), keine einzige hat eine 1 unten rechts oder Einsen auf der Diagonale. Wird nicht gebraucht.
- 20 Netze in Modellen mit Skelett gehören zu keiner Gruppe; sie werden ohne Knoten (im Figurenraum) gezeichnet. Ob das Spiel sie zeigt, ist offen.

### Flächen

Häufigkeit der Flags über alle 388 CHR (belegt): 0x08 42.299, 0x02 20.993, 0x01 2.472, 0x18 1.131, 0x12 236, 0x11 89, 0x00 12, 0x04 12, 0x14 4. Bit 0x10 kommt nur zusammen mit 0x01, 0x02, 0x04 oder 0x08 vor (vermutet: beidseitig; silvie nennt 0x16, was als Bitmaske nicht passt).

**Texturflächen** (ohne 0x08): Die Felder je Ecke sind anders zu lesen als in `model.h` benannt. Das u16 "Farbe" ist der Nachkommateil von u, das s16 davor der Nachkommateil von v: u = (u << 16 | Farbe) / 65536, v = (v << 16 | ?) / 65536, also 16.16-Festkomma. Dazu kommt der Materialversatz der Fläche (0x7f01): Spalte = Versatz mod Breite, Zeile = Versatz div Breite (Rechnung wie silvie). Belegt: alle 70.463 Ecken mit Flag 0x02 liegen damit in der Textur. Am Bild: Davids Gesicht, Beths Gesicht und die Haut des Dämons (`apocalyp.chr`) sitzen richtig. Flags 0x01 und 0x04 werden ebenso gezeichnet (am Bild unauffällig); ob 0x01 durchsichtige Texel bedeutet, ist offen.

**Farbflächen** (0x08): Jede Ecke trägt einen Palettenindex. Die Textur enthält an der Spalte des Materialversatzes eine Farbleiter, z. B. in `david.chr` Material 0 = Indizes 87 bis 92, Material 2 = 1 bis 6 (belegt am Speicherbild der Textur). 146.977 Eckindizes stehen in der Spalte ihres Materials, 3.939 nicht (97,4 %, belegt); 8 Flächen nennen ein Material jenseits der Liste. Gezeichnet wird wie bei silvie: jede Ecke bekommt die Zeile ihres Index in der Spalte, die Fläche wird als Textur entlang dieser Spalte gezeichnet. So verläuft die Farbe zwischen den Ecken über die Leiter (Gouraud-Schattierung über Palettenrampen, vermutet als Absicht der Daten). Fehlt ein Index in der Spalte, wird die Fläche einfarbig mit dem Index der ersten Ecke gezeichnet. Bei David sind es 140 Farbflächen über die Leiter, keine einfarbige.

## Rasterer

- Eingabe: Ecken im Kameraraum (x rechts, y oben, z Abstand), u und v in Texeln, 8-Bit-Textur mit Palette oder eine feste Farbe.
- Schnitt an der nahen Ebene (Sutherland-Hodgman), dann Fächer um die erste Ecke. Für nicht konvexe Flächen ist das falsch; der Zusatz hinter den Flächen in 7 Dateien sieht nach einer Zerlegung in Dreiecke aus (vermutet, `docs/formate.md`) und ist noch nicht genutzt.
- Kantenfunktionen mit Füllregel oben links: Nachbardreiecke teilen jeden Bildpunkt genau einmal (Test: Quadrat aus zwei Dreiecken = genau 400 Bildpunkte).
- Z-Puffer mit 1/z; u/z, v/z und 1/z werden linear im Bild interpoliert, das ergibt richtige Perspektive (Test mit schräger Fläche: Texelgrenze bei Bildspalte 32 statt 25).
- Keine Rückseitenentfernung, keine Beleuchtung (die Schattierung steckt in den Farbleitern und Texturen), Texel ohne Filter.
- Aufwand: David hat 176 Flächen, der Dämon 1.378; beide zeichnen ohne erkennbare Verzögerung. Ein Direct3D-Weg ist für die Figuren nicht nötig (vermutet, Messung auf dem XP-Testrechner offen).

## ANM und AN2 (Animationen)

Bestand: 1.591 `.anm` (554 in `chars/anims`, die übrigen in den Ordnern der Figuren) und 14 `.an2` (nur `chars/david`). Beide haben denselben Aufbau. Alle 1.605 Dateien liest `parse_animation` ohne Fehler (belegt).

### Aufbau (belegt)

Kopf 14 x u32:

| Feld | Inhalt | Befund |
|---|---|---|
| 0 | Art | 0: 990 Dateien, 4: 517, 5: 45, 6: 42, 1: 7, 2: 2, 3: 2. Bedeutung offen; 4 tritt bei den generischen Tieranimationen mit 48 Knoten auf (`apoc*`, `dog*`) |
| 1 | letzte Bildnummer | kein Schlüssel liegt dahinter (belegt) |
| 2 | Schleife | 0 oder 1; 1 bei Dauerschleifen wie `stdstill`, `walk`, `run` (vermutet) |
| 3 | Knotenzahl | gleich der Knotenzahl des CHR im selben Ordner nur in 385 von 1.041 Fällen; vermutet Zahl der bewegten Knoten |
| 4, 5, 6 | Zahl der Lage-, Dreh-, Größenspuren | |
| 7 bis 13 | 0 | |

Dann drei Listen mit Versätzen (u32 je Spur, in dieser Reihenfolge), relativ zum Datenanfang direkt hinter den Listen. Die am weitesten hinten liegende Spur endet genau am Dateiende (belegt); dass die Spuren ohne Lücke aufeinander folgen, zeigte eine Auswertung außerhalb des Tests.

Spurkopf: u8 Art (0 Lage, 1 Drehung, 2 Größe, immer gleich der Liste), u8 Knotenindex ins Skelett des CHR, u8 Schlüsselzahl (höchstens 75), u8 unbekannt (0; nur in den drei gleichen Dateien `cagen`, `chiaro`, `fastmonk/knockdwn.anm` stehen dort die Zeichen 'O' und 'T', Speicherreste. Wer die ersten zwei Byte als u16 Schlüsselzahl liest, liest dort über das Dateiende hinaus).

Schlüssel: u32 Bildnummer, dann

- Lage und Größe: f32[3].
- Drehung: f32[3] Achse, s32 Winkel in 1/256 Grad, f32[4] Quaternion (x, y, z, w) mit Länge 1. Achse und Winkel beschreiben die Drehung seit dem vorigen Schlüssel: q = q_vorher * Delta(Achse, Winkel). Belegt an 244.805 Schlüsseln, 18 passen nicht (Rundung bei sehr kleinen Winkeln). Das ist die Art der Drehschlüssel von 3D Studio; die Engine nutzt nur das absolute Quaternion.

The values are floating point, except in the 86 files below. Es gibt keine Matrizen und keine Euler-Winkel.

Abweichungen (belegt):

- 11 Dateien bestehen nur aus dem 56-Byte-Kopf ohne Spuren: `anims/human.anm`, `anims/lark.anm`, `anims/lift.anm`, `anims/silv_orb.anm`, `draco/draco.anm`, `dragade/draco.anm`, `firel/human.anm`, `firesprt/human.anm`, `lark/lark.anm`, `silv_orb/silv_orb.anm`, `yimpboss/yimpboss.anm`.
- 4 Dateien in `chars/pig` (`runf`, `sitdown`, `standup`, `walkf`) haben einen anderen Aufbau: Feld 2 = 20, Spurzahlen 0, ab Feld 9 andere Werte. Offen; der Leser meldet sie als `other_layout`.
- 86 files (for example `anims/2hurrtmp.anm`, `anims/beefly.anm`, `gbee/beefly.anm`) hold positions, axes, quaternions and scales as 16.16 fixed point instead of f32. Nothing in the head says so; the reader decides by the first rotation, which has length 1 in only one of the two readings (tests `animations`, `animation_fixed_point`). Until then these 21,177 keys counted as broken and were dropped.

### Zuordnung zum Skelett

- Der Knotenindex der Spur ist der Index ins CHR-Skelett. Bei `david/stdstill.anm` und `david.chr` passen Knotenzahl (46) und Lagen grob (Knoten 3: Datei 0, 40, -13; CHR 0, 39,7, -13,7). In 22 Dateien zeigen Spuren auf Knoten jenseits des CHR im selben Ordner (z. B. `hound/*.anm` auf Knoten 48 bei 48 Knoten); diese Spuren werden übergangen.
- Lagespuren: Knoten 0 trägt die Fortbewegung (`walk.anm`: z von 0 auf 228 in 30 Bildern), Knoten 1 das Wippen der Hüfte. Die absoluten Lagen gehören zum Skelett, für das die Animation gemacht wurde: in `anims/apocwalk.anm` sitzt Knoten 1 auf y = 109, in `apocalyp.chr` auf 325, und mit den Lagen aus der Datei fällt der Dämon in sich zusammen (`m3-apocalyp-apocwalk-lagen-aus-anm`; bei David ist der Unterschied kaum zu sehen, `m3-david-anim-*` gegen `m3b-david-*`). Die Engine nimmt deshalb die Knotenlage aus dem CHR und addiert nur die Änderung der Lagespur seit ihrem ersten Schlüssel (vermutet; am Bild richtig bei David und beim Dämon).
- Größenspuren: Davids `stdstill.anm` atmet über Knoten 2 (bis 1,1) und 3 (bis 0,9) (belegt). 79.407 Größenschlüssel sind gleichmäßig, 1.813 nicht (z. B. `angus/angkik.anm`); in welchen Achsen die ungleichmäßigen gelten, ist offen.

### Achsen der Drehungen (belegt an der Exe)

Die Lagen in ANM und CHR stehen in den Achsen der Engine (y oben, Blick nach +z), die Quaternionen nicht. Das Original rechnet sie in `0x4da150` von `silver.exe` um: aus (x, y, z, w) der Datei wird (-x, z, -y, w), dann macht `0x4dbf40` daraus die übliche Drehmatrix. `0x46c050` ruft beides je Knoten auf.

Bis SIL-6205 stand hier (-x, -z, y, w), aus den Achsen der Quellnetze in `chars/anims/shapes/*.as` hergeleitet und "am Bild" für richtig gehalten. Zwei Vorzeichen waren falsch, die Figuren standen und gingen mit gekreuzten Füßen. Zahlen (x von `LFoot`, Knoten 31, minus x von `RFoot`, Knoten 34, in Bild 0 von `stdstill.anm`):

| | vorher | jetzt |
|---|---|---|
| David | -4 und +11, also gekreuzt (-15) | +26 und -34, Abstand 60 |
| Mittel über 35 Figuren mit 46 Knoten | -10 | +67 |

Test `model_anim_feet_apart`: bei jeder dieser 35 Figuren stehen die Füße mindestens 20 auseinander, auf derselben Seite wie in der Ruhelage; mit der alten Umrechnung schlägt er fehl. Der tiefste Punkt von David (Test `animations`) liegt in `stdstill.anm` bei 3,6, in `walk.anm` zwischen 3,0 und 12,7, beim Rennen zwischen -13,1 und 32,5 (Flugphase). Er war mit der falschen Umrechnung fast gleich und taugt deshalb nicht als Beleg.

Gegenprobe am Original: Im Übungskampf vor Davids Haus ([Video](https://www.youtube.com/watch?v=_j9ytNQxBio&t=714s)) stimmen Davids Kampfhaltung (`headchop.an2`, Bild 0, Kurzschwert) und der Schwung nach links Bild für Bild überein: Stellung der Füße, Lage der Klinge, abgewandter Kopf im Schwung.

Die Namen `LFoot` und `RFoot` sind im Bild vertauscht, siehe "Maßstab und Lage" in `docs/module-szene.md`.

### Bildrate (belegt: 30 je Sekunde)

Die Dateien nennen keine Zeit. `walk.anm` legt in 30 Bildern 228 Einheiten zurück, David ist 231 Einheiten groß. Das Original tickt mit 30 Bildern je Sekunde (Mindestzeit je Bild 33 ms, `docs/module-spiel.md` Abschnitt Taktrate), also 228 Einheiten je Sekunde beim Gehen; `rules::kAnimFps` und die Ansichten nehmen 30.

## AS und S3D (`chars/anims/shapes`)

- `.as` (67): Text, ASCII-Export von 3D Studio: `Origin`, `Named object: "LCalf"`, `Tri-mesh, Vertices: n Faces: m`, `Mapped`, Ecken mit X, Y, Z, U, V, Flächen mit A, B, C, Kantenflags, `Material:"DVD LEG K"`, `Smoothing`. Je Datei ein Objekt (Davids Glieder, Haarteile, die Teile von `UBER*`). Quellnetze, aus denen die CHR entstanden sind (vermutet); hier nur als Beleg für die Achsen genutzt.
- `.s3d` (36): binär, 648 bis 4.620 Byte, Kopf mit kleinen u32 (`0x358, 3, 0x8e2, 0, 8, 4, 4, 1`), dann s16-Werte, die wie Ecken aussehen, und Speicheradressen (`0x596c88`). Offen.

## Bilder

Im Bilderordner (`screenshots` in `.local/machine.json`), alle vom Entwicklungsrechner, 640x480:

| Datei | Inhalt |
|---|---|
| `m3-david-ruhelage.png`, `m3-david-ruhelage-seite.png` | David in der Ruhelage von vorn und von der Seite |
| `m3-david-stdstill.png` | erster Versuch mit den Rohquaternionen (falsch, verdreht) |
| `tmp-qmode1.png` bis `tmp-qmode5.png` | `stdstill.anm` mit weiteren Achsenvarianten (Vergleich) |
| `m3-quat-vergleich-walk-roh.png`, `m3-quat-vergleich-run-ohne-kehrwert.png` | Gehen und Rennen mit falscher Achsenwahl |
| `m3-david-anim-*.png`, `m3-apocalyp-apocwalk-lagen-aus-anm.png` | richtige Drehungen, aber noch absolute Lagen aus der ANM |
| `m3b-david-stdstill.png`, `m3b-david-walk-seite.png`, `m3b-david-run.png`, `m3b-david-revslice.png` | Stand vor SIL-6205, Drehungen noch falsch: David mit `stdstill.anm`, `walk.anm`, `run.anm`, `revslice.an2` |
| `m3b-apocalyp-ruhelage.png`, `m3b-apocalyp-apocwalk.png` | Dämon in Ruhelage und mit `apocwalk.anm` (Kopffeld 0 = 4) |
| `m3b-beth-bethwalk.png` | Beth mit `bethwalk.anm` |
| `SIL-6205/*-before.png`, `SIL-6205/*-after.png` | David, ein Grunt und Sekune, stehend und gehend, vor und nach der Korrektur; `2-david-fighting-stance-original.png` das Original |

## Offen

- Kopffeld 0 der ANM (0 bis 6), Feld 3 (Knotenzahl), Zusammenhang mit dem Skelett der Figur.
- Welche Animation zu welcher Figur gehört (generische in `chars/anims` gegen eigene im Ordner), vermutlich über die SCT-Skripte.
- Bildrate, Übergänge zwischen Animationen, Nutzung der Fortbewegung in Knoten 0.
- Achsen ungleichmäßiger Größenspuren; die 4 ANM in `chars/pig`; S3D.
- Flags 0x01, 0x04, 0x10 und 0x00 der Flächen; 3.939 Farbindizes außerhalb der Materialspalte; Zusatz hinter den Flächen (Zerlegung nicht konvexer Flächen?).
- Kamera und Maßstab im Raum (PAK-Abschnitt 5), Verdeckung durch den Hintergrund: Meilenstein 3, zweiter Teil.
- Lauf auf dem XP-Testrechner (zurzeit in der Werkstatt).
