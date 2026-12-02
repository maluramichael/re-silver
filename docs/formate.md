# Dateiformate von Silver

Stand 02.12.2026, geprüft an der GOG-Fassung 1.23 deutsch (Build 22789). "Belegt" heißt: der Leser in `engine/assets/` liest alle Dateien dieser Art fehlerfrei und `tests/test_assets.cpp` prüft es bei jedem Bau. "Vermutet" heißt: Deutung ohne Gegenprobe.

## Bestand

Unter `silver/` liegen 10.284 Dateien (1,63 GB): `chars/` (Figuren, Animationen), `levels/<gebiet>/<raum>/` (Räume), `sprites/`, `sound/`, `intro/`. Im Hauptordner `fixed.pal` und `options.pal` (je 768 Byte).

| Endung | Zahl | Inhalt | Stand |
|---|---|---|---|
| `.pak` | 308 | Raumarchiv: Hintergrund, Palette, Verdeckung, Geometrie, Kamera, Farbwürfel | belegt, Teile der Geometrie offen (`docs/module-room.md`) |
| `.chr` | 388 | 3D-Modell mit Textur und Skelett | belegt, Darstellung mit Textur und Skelett (`docs/module-figuren.md`) |
| `.anm` | 1.591 | Animationen zu den Modellen | Aufbau belegt, Achsen am Bild belegt (`docs/module-figuren.md`) |
| `.an2`, `.as`, `.s3d` | 14, 67, 36 | AN2 wie ANM lesbar; `.as` sind Quelltexte aus 3D Studio; `.s3d` offen | teils (`docs/module-figuren.md`) |
| `.spr` | 50 | Spritesammlung der Oberfläche | belegt |
| `.raw` | 2 | Vollbild (Titel `levels/menu.raw`, `levels/global/jarrah.raw`) | belegt |
| `.eng` | 119 | Dialogtexte, verschlüsselt | belegt |
| `.sct` | 461 | Raumskripte | belegt, Bedeutung der Funktionen offen (`docs/module-script.md`) |
| `.smk` | 362 | Smacker-Filme (Zwischensequenzen, Raumanimationen) | offen |
| `.wav` | 3.231 | Ton und Sprache | offen |
| `.ogg`, `.smg`, `.ogv` | 3.231, 359, 4 | Zusätze der GOG-Fassung (Ogg-Fassungen der WAV, `.smg` neben jedem `.smk`, Theora neben den AVI) | nicht gebraucht, die Engine nimmt die Originalformate |

Die GOG-Exe ist eine Portierung auf SDL2 und OpenGL (`sdl2.dll`, `shaders/`), mit der Engine hier hat sie nichts zu tun.

## RNC ProPack (Methode 1)

Alle 308 PAK beginnen mit `RNC\x01` und lassen sich entpacken, beide Prüfsummen stimmen (belegt). Kopf 18 Byte big-endian: Methode, ungepackte und gepackte Größe, zwei CRC-16 (Polynom 0xA001 gespiegelt, Start 0, also CRC-16/ARC; Prüfwert von "123456789" ist 0xBB3D, im Test). Danach je Block drei Huffman-Tabellen (Literallängen, Abstände, Längen; je 5 Bit Anzahl und 4 Bit je Codelänge), 16 Bit Stückzahl, dann abwechselnd Literalläufe und Rückverweise (Abstand + 1, Länge + 2). Bits kommen LSB-zuerst aus 16-Bit-Wörtern; Literalbytes stehen ab dem zuletzt vorgeladenen Wort im Bytestrom. Quelle: dernc von Jon Skeet (in silvie, nur gelesen). Code: `engine/core/rnc.cpp`.

## RAW und Palette

Kopf 44 Byte (11 x u32): `0`, Breite, Höhe, `1`, Pixelbytes (= Breite x Höhe), Zeilenbreite (= Breite), dann 5 Werte, die nach Speicheradressen aussehen (`menu.raw`: `0x4837ac`, `0x48302c`, ...). Danach 768 Byte Palette (RGB, 8 Bit je Kanal), dann die Pixel von oben nach unten. Belegt am Titelbild (Bildschirmfoto im Bilderordner) und an allen PAK-Hintergründen. Feldfolge nach silvie `raw.h`.

## PAK (Raumarchiv)

Entpackt eine Folge längenpräfixierter Abschnitte (u32 Länge, Daten), bei allen 308 genau 7 bis zum Dateiende (belegt):

| Nr | Größe | Inhalt | Stand |
|---|---|---|---|
| 0 | 44 | RAW-Kopf des Hintergrunds | belegt |
| 1 | 768 | Palette des Raums | belegt |
| 2 | Breite x Höhe | Hintergrundbild, 8 Bit | belegt, Bild sieht richtig aus (`gno/boilarea`) |
| 3 | schwankt (`gno/boilarea`: 238.936) | Verdeckung: Kacheln 32x32 mit Tiefenlagen (16.16) und 1-Bit-Masken als Läufe | belegt |
| 4 | schwankt (275.572) | 3D-Geometrie: Raster, Indexliste, Dreiecke, Flächen zu 48 Byte, Ecken; Böden an den Flags erkennbar | Aufbau belegt, Raster, Dreiecke und Laufnetz offen |
| 5 | immer 112 | Kamera: Brennweite, Auge, Ziel, Rollwinkel, Filmbreite (3D Studio), Rest 0 | belegt (Drahtgitter liegt auf dem Hintergrund) |
| 6 | 262.144 | Farbwürfel 64x64x64: nächster Palettenindex zur Mitte jeder Farbzelle (alte Vermutung Licht-/Mischtabelle widerlegt) | belegt an allen 308 |

Hintergründe: 179 Räume in 640x480, die übrigen größer in 45 Maßen bis 992x992, 960x1280 und 848x1440, die Ansicht scrollt. Einzelheiten, Belege und offene Punkte: `docs/module-room.md`. Nicht jeder Raumordner hat `<raum>.pak`: `rain/scaledn1` enthält nur `rep1.pak` (offen, `list_rooms` und `room_pak` setzen den Namen noch voraus).

## SPR (Sprites)

Kopf 7 x u32: Dateigröße - 4, Kennung, Art (0 Lauflängen: 29 Dateien, 1 mit Maske: 18, 2 roh: 3), Bildzahl, ?, Animationszahl, ?. Je Bild 5 x u32 (Datengröße, Breite, Höhe, links, oben). Bei Animationen erst je eine Speicheradresse (ohne Bedeutung), dann je Animation Bildzahl, Verzögerung, Indexzahl, erstes Bild, ?, Indexliste. Danach die Bilddaten. Feldbreiten nach silvie (`unsigned` = u16, `unsigned long` = u32), belegt an allen 50.

- Lauflängen: u16 Breite, u16 Höhe, je Zeile u16 Bytezahl und Läufe (s8 < 0: durchsichtig, sonst so viele Farbbytes).
- Mit Maske: u16 Maskengröße, je Zeile u16 Laufzahl und s8-Läufe, dann Breite x Höhe Farbbytes (an `acidorb.spr` Zeile für Zeile geprüft). Danach folgt bei allen Maskenbildern ein Nachspann von 7 bis 306 Byte, Aufbau offen (sieht nach Lauflängen mit Farbwerten aus, vermutet: Kantenglättung).
- Die Indexliste einer Animation ist ein kleines Programm: Werte ab 0 sind Bilder, negative sind Befehle. Gesehen: `-1, 5` am Ende der meisten Listen, `-4` am Ende von Einzelbildern, `-7` am Anfang in `glass.spr`. Bedeutung offen (vermutet: Sprung/Schleife, Halt).
- Fehler im Original: `bigguns.spr` (Animationen auf Bild 2 und 3 bei 2 Bildern) und `spinall.spr` (74 statt 30 Bilder, auch silvie korrigiert das). Die Engine muss Indizes prüfen.
- Farben aus `fixed.pal` (`c_items.spr` und `direct.spr` sehen im Bildschirmfoto richtig aus).

## ENG (Dialoge)

Die ganze Datei ist verknüpft: Byte i XOR (k[i mod 3] - 4 x (i div 3)) mit k = `52 a6 fa` (silvie `eng.c`). Danach Kopf 8 x u32 (Dateigröße, Ereignisse, Themen, Antworten, 4 x ?), Ereignisse (Themenzahl, 5 x ?, Name, Auslöser, Themennamen), Themen (Antwortzahl, 4 x ?, Name, Antwortnamen), Antworten (Name, Figur, Farbe, Animation, Text). Belegt an allen 119 (2.483 Antworten, Größenfeld trifft die Datei genau). Zeichensatz der Umlaute noch nicht geprüft (vermutet Windows-1252).

## CHR (Modelle)

Abschnittsbaum (u32 Kennung, u32 Größe): `0x8000` Hülle, `0x8001` Wurzel mit `0x7f01` Materialversätze, `0x7f03` Netze (je `0x7f02`), `0x7f04` Textur, `0x7f05` Knoten, `0x7f06` Netzgruppen. Feldfolge nach silvie `chr.h`, Einzelheiten in `engine/assets/model.h`. Belegt an allen 388 (11.531 Netze). Eigene Befunde:

- Textur: Der Größenwert des Abschnitts ist immer genau 8 Byte kleiner als Kopf (48) + 4 x Höhe + Pixel, auch bei der leeren Textur von `lift.chr`. Pixelversatz = 48 + 4 x Höhe. Kopffelder 8 bis 12 und die Zeilenwerte sind Speicheradressen und Maschinencode-Reste (Zeilenwerte steigen um die Breite).
- 93 Netze in 7 Dateien (`mouse`, `item`, `bipen`, `oldman`, `r_david`, `sgboss`, `uber`) haben nach den Flächen einen Zusatz unbekannten Aufbaus mit Eckindex-Dreiergruppen (vermutet: Zerlegung nicht konvexer Flächen in Dreiecke).
- `oldman.chr`: Knotenabschnitt mit Knotenzahl 0, erstem Feld 18 und 246 Byte in anderem Aufbau. Sonst ist das erste Feld 0 bis 6 und der Abschnitt genau 8 + 16 x Knotenzahl groß.
- Ecken einer Fläche tragen im zweiten Feld Speicheradressen (`0x596b38`), vermutet ohne Bedeutung.

## Weitere Formate

- SCT (Raumskripte): `docs/module-script.md`. Erstes Wort ist eine Prüfsumme über alle folgenden Bytes (eigener Befund), Code als Anweisungsbaum gelesen.
- ANM und AN2 (Animationen), Palette der Figuren (`fixed.pal`, Indizes 1 bis 119 in allen Raumpaletten gleich), Texturkoordinaten in 16.16: `docs/module-figuren.md`.
- Noch nicht angesehen: S3D, SMK (Smacker, öffentlich beschrieben), WAV (Standard-RIFF vermutet).
