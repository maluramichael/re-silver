# Modul Video: Smacker-Filme, AVI, Raumanimationen

Stand 02.12.2026, geprüft an der GOG-Fassung 1.23 deutsch (Build 22789). Meilenstein 7. Code: `engine/video/smacker.h/.cpp` (Smacker-Dekoder), `engine/video/avi.h/.cpp` (AVI-Leser, IMA ADPCM), `engine/video/room_anim.h/.cpp` (Lage der Raumanimationen aus den Raumskripten), `engine/video/pcm.h` (Tonschnittstelle), Ansicht `app/video_view.h/.cpp`, Test `tests/test_video.cpp` (Filter `smacker`, `avi`, `ima`, `room_anim`).

"Belegt" heißt: an allen Dateien geprüft und im Test festgehalten, oder am Bild gegengeprüft. "Vermutet" heißt: Deutung ohne Gegenprobe. "Offen" heißt: nicht geklärt.

## Quellen

| Quelle | Wofür | Umgang |
|---|---|---|
| MultimediaWiki, Seite "Smacker" (wiki.multimedia.cx) | Kopf, Bildtabellen, Huffman-Bäume, Blockarten, Palette, Ton | öffentliche Formatbeschreibung, danach eigenständig geschrieben |
| FFmpeg `libavcodec/smacker.c`, `libavformat/smacker.c` (LGPL) | Klärung einzelner Stellen: Escape-Werte der großen Bäume und ihr Rücksetzen je Bild, Reihenfolge der Pixel im Vollblock, Reihenfolge der Ton-Startwerte | nur zum Verständnis gelesen, nichts übernommen |
| Microsoft "AVI RIFF File Reference", BITMAPINFOHEADER, WAVEFORMATEX | AVI-Aufbau | öffentliche Beschreibung |
| Microsoft "Multimedia Standards Update" (1994) und IMA "Recommended Practices for Enhancing Digital Audio Compatibility in Multimedia Systems" (1992) | IMA ADPCM: Blockaufbau, Schritt- und Indextabelle | öffentliche Beschreibung, Tabellen sind Teil der Norm |
| FFmpeg `libavcodec/indeo3.c` (LGPL) | Lage von Version und Bildmaßen im Indeo-3-Bildkopf | nur gelesen, nichts übernommen |
| silver-reversing-sct (nadavshemesh), `docs/catalog/functions.md`, `gamevars.md`, `out/*.tsct` | Namen `play_2d_anim` (Funktion 160), `SMACKER_X`, `SMACKER_Y` | nur gelesen (ohne Lizenz) |
| ffmpeg 7.1.1 (Programm, auf dem Entwicklungsrechner installiert) | einmaliger Abgleich der dekodierten Bilder | nur als Prüfwerkzeug ausgeführt, nicht Teil der Engine |

## Bestand

| Art | Zahl | Ort |
|---|---|---|
| `.smk` | 362 | 6 Zwischensequenzen unter `intro/` (boat2, boxrlo, eroom3, outroa, silver2, spindown), 356 Raumanimationen in den Raumordnern `levels/<gebiet>/<raum>/` |
| `.avi` | 4 | `intro/`: intro (190 MB), info, out2, outcomp |

`.smg` neben jeder SMK und `.ogv` neben den AVI sind Zusätze der GOG-Fassung und werden nicht benutzt.

## Smacker

### Aufbau (MultimediaWiki, belegt)

| Teil | Inhalt |
|---|---|
| Kopf, 104 Byte | `SMK2`/`SMK4`, Breite, Höhe, Bildzahl, Bildrate, Flags, 7 x Tongröße, Baumgröße, 4 x Baumspeichergröße (MMap, MClr, Full, Type), 7 x Tonrate, frei |
| Bildgrößen | (Bildzahl + Ringbild) x u32, untere 2 Bit Flags |
| Bildarten | (Bildzahl + Ringbild) x u8: Bit 0 Palette, Bit 1 bis 7 Tonspur 0 bis 6 |
| Bäume | ein Bitstrom mit den vier großen Huffman-Bäumen MMap, MClr, Full, Type |
| Bilder | je Bild: Palettenblock (falls Bit 0), Tonblöcke, Videobitstrom |

Bitstrom: Bytes nacheinander, in jedem Byte das niedrigste Bit zuerst; Mehrbitwerte ebenso vom niedrigsten Bit an.

Huffman-Bäume: ein kleiner Baum (8-Bit-Blätter) wird rekursiv gelesen, Bit 1 heißt Verzweigung (erst Zweig 0, dann Zweig 1), Bit 0 heißt Blatt mit 8 Bit Wert. Ein großer Baum (16-Bit-Blätter) hat: Präsenzbit, kleinen Baum der unteren Bytes (Präsenzbit, Baum, Nullbit), kleinen Baum der oberen Bytes, drei 16-Bit-Escape-Werte, die Baumstruktur (Blatt = unteres Byte aus dem ersten, oberes aus dem zweiten kleinen Baum), Nullbit. Ein Blatt mit einem Escape-Wert wird zum Platzhalter für einen der drei zuletzt gelieferten Werte; nach jedem gelieferten Wert, der vom jüngsten abweicht, rücken die drei Plätze weiter. Die Plätze beginnen in jedem Bild bei 0.

Videobitstrom: Blöcke zu 4 x 4 Pixeln zeilenweise. Der Type-Baum liefert je Kette Art (Bit 0-1), Lauflänge (Bit 2-7: Index 0 bis 58 heißt 1 bis 59 Blöcke, 59 bis 63 heißen 128 bis 2048) und Füllfarbe (Bit 8-15). Arten: Mono (zwei Farben aus MClr, 16-Bit-Maske aus MMap, je Zeile 4 Bit), Voll (je Zeile zwei Werte aus Full: erst Pixel 2 und 3, dann 0 und 1), Leer (Block bleibt aus dem vorigen Bild), Füllung.

Palette: Länge in 4-Byte-Einheiten im ersten Byte; dann Befehle: Bit 7 = Einträge übernehmen, Bit 6 = Einträge aus der vorigen Palette ab einem Index kopieren, sonst Rot, Grün, Blau zu je 6 Bit. 6 Bit werden mit `(v << 2) | (v >> 4)` auf 8 Bit gebracht (dieselben Werte wie die Tabelle im Wiki).

### Befunde an allen 362 Dateien (Test `smacker_all`, `smacker_known`)

- Nur `SMK2`, kein `SMK4`. Kein Film hat Ton: alle Tongrößen und Tonraten im Kopf sind 0. Die Engine spielt den Raumton also nicht über die Filme.
- Kopf + Tabellen + Bäume + Summe der Bildgrößen ergeben bei allen Dateien genau die Dateigröße. Die unteren 2 Bit der Bildgrößen sind überall 0 (das Schlüsselbild-Flag wird nicht benutzt), die Bildarten tragen nur das Palettenbit (370 Palettenblöcke).
- Alle 21.058 Bilder und die 269 Ringbilder dekodieren; der Videobitstrom jedes Bilds geht bis auf weniger als 32 Bit auf (vermutet: Bilder auf 4 Byte aufgefüllt). Blöcke: Mono 7,7 Mio., Voll 13,6 Mio., Leer 52,7 Mio., Füllung 2,4 Mio.
- Bildraten: -4166 (24 Bilder/s, 145 Dateien), -7100 (14,1/s, 134), -5555 (18/s, 19), -7142 (11), -6666 (11), -3333 (9), 100 (positiv: 100 ms, 5) und Einzelne. Regel aus dem Wiki: positiv ms je Bild, negativ in 1/100 ms, 0 heißt 10 Bilder/s.
- Maße: alle durch 4 teilbar; Zwischensequenzen 640 x 480 (silver2), 640 x 224 (outroa, spindown), 656 x 240 (boxrlo, eroom3), 224 x 224 (boat2); Raumanimationen von kleinen Teilen (24 x 32) bis 480 x 436.
- Flags: 93 Dateien 0, 267 Dateien 1 (Ringbild), 2 Dateien 5 (`chains/bigroom8/torch1`, `torch2`: Ringbild und Bit 2 "Y-verdoppelt"). Belegt für Bit 2: erst mit verdoppelten Zeilen liegen die Fackeln an der Skriptlage deckungsgleich auf dem Hintergrund (ohne Verdopplung war eine verschobene Lage besser). Bit 1 (Y-verschränkt) kommt nicht vor.
- Ringbild: ein zusätzliches Bild am Ende, Differenz vom letzten zum ersten Bild, damit Schleifen ohne Neustart laufen. In 182 von 269 Dateien ergibt es pixelgleich Bild 0, sonst nur ungefähr (Smacker ist verlustbehaftet, schlechteste Datei 72 % gleiche Pixel). Dass das kein Dekoderfehler ist, zeigt der Abgleich unten: ffmpeg liefert dieselben Ringbilder.
- Abgleich mit ffmpeg 7.1.1 (einmalig, Skript im Scratchpad, über den Hilfsfall `smacker_dump` im Test): alle 361 Dateien außer `outroa.smk` (zu groß als Rohdatei), 19.288 Bilder einschließlich Ringbild, RGB pixelgleich. `outroa.smk` (2.039 Bilder) ist nur über den aufgehenden Bitstrom belegt.

Nicht an echten Daten geprüft (kein Film hat Ton): der Tonteil des Dekoders (DPCM 8/16 Bit, Mono/Stereo, roh). Er ist nach Wiki und FFmpeg geschrieben und liefert über `PcmCallback`; Bink-Ton (SMK4) wird abgelehnt. SMK4-Vollblöcke (mit Untermodi) werden abgelehnt.

## Raumanimationen: Lage im Raum

Die Raumskripte setzen vor dem Aufruf von Spielfunktion 160 die Spielvariablen `SMACKER_X` und `SMACKER_Y`, Beispiel `gno/boilarea` Skript 14: X = 224, Y = 144, dann `play_2d_anim("boilbelt", 1, 1, 0)`. Namen aus dem Katalog von silver-sct. Eigener Befund: in der Datei tragen die beiden Spielvariablen die Nummern 22 und 23 (Operand `0 2 0 22 4`), der Katalog zählt sie als 23 und 24.

Belegt (Test `room_anims`, alle 264 Raumskripte mit PAK, jeder Raumordner einmal; die erste Zählung mit 413 Aufrufen enthielt Räume mit mehreren PAK doppelt, korrigiert bei der Zusammenführung mit der Navigation):

- 325 Aufrufe von `play_2d_anim`, alle mit Namen aus dem Datenabschnitt; zu jedem liegt `<name>.smk` im Raumordner, und vor jedem steht im selben Skript eine Zuweisung von `SMACKER_X/Y`.
- Mit `SMACKER_X/Y` als linker oberer Ecke in Hintergrundpixeln (nicht Bildschirm, auch in scrollenden Räumen) liegt jede Animation ganz im Hintergrund.
- Das erste Bild gleicht dem Hintergrund an dieser Stelle im Mittel zu 87 % der Pixel (Farbe je Kanal auf 12 genau), 316 von 325 zu mindestens 50 %. Bei 317 von 325 ist die Skriptlage die beste Lage unter allen Verschiebungen bis 6 Pixel.
- 308 von 325 Animationen haben die Palette ihres Raums (je Kanal auf 4 genau). Die Ansicht nimmt immer die Palette der SMK.
- 318 der 356 Raum-SMK werden von einem Raumskript abgespielt. 38 nennt kein Skript, darunter alte Stände (`atro/atro8/oldatro8`, `haven/h_torain/oldsmack`) und Dateien mit dem Namen des Raums (`gno/boilarea/boilarea.smk` 200 x 280, `rain/river/river.smk`); wofür sie gedacht waren, ist offen.

Ausreißer (Pixel gleich unter 50 %): `atro/atro8 at8open`, `chains/arches stairs`, `lmetalon/met_beam r_column`, `spires/la_madel dooropen`, `verdante/barrlink barrlink` (30 bis 50 %, Skriptlage trotzdem die beste: vermutet, das erste Bild zeigt einen anderen Zustand als der Hintergrund, etwa eine offene Tür), `verdante/dockside docksid2` und `dockboat` (11 und 29 %, eine Nachbarlage passt besser; offen, die Dateien gibt es auch in `verdante/docksid2`).

### Zusammenhang mit den Zusatzsätzen der Verdeckung

`docs/module-room.md` beschreibt in Abschnitt 3 der PAK "Zusatzsätze" in 12 Räumen. Belegt (Test `room_anim_occlusion_sets`): jedes ihrer 15 verschiedenen Rechtecke berührt eine Raumanimation an ihrer Skriptlage; 9 davon sind genau der auf 32er-Kacheln erweiterte Umriss einer Animation (zum Beispiel `gno/courtyrd`: Animation bei 480,200 mit 168 x 152, Sätze bei 480,192 mit 192 x 160), 2 enthalten eine, 3 überlappen nur. `gno/courtyrd` hat 19 Sätze für die 19 Bilder von `courtyrd.smk`.

Vermutet: Zusatzsätze ersetzen die Verdeckungskacheln unter einer Raumanimation, bei `courtyrd` je Bild, sonst einmal für den Zustand nach der Animation (offene Tür, Gatter). Offen: `palace/s_circle` mit 45 Sätzen bei 90 Bildern, und woran das Original erkennt, welcher Satz zu welchem Bild gehört.

## AVI

### Belegt (Test `avi_headers`, alle 4 Dateien)

| Datei | Bild | Bilder | Ton |
|---|---|---|---|
| `info.avi` | 640 x 480 | 185 | IMA ADPCM Stereo 22.050 Hz, Block 1.024 Byte |
| `intro.avi` | 640 x 224 | 10.908 (436,3 s) | IMA ADPCM Stereo 44.100 Hz, Block 2.048 Byte |
| `out2.avi` | 640 x 224 | 1.433 | wie intro |
| `outcomp.avi` | 640 x 224 | 883 | wie intro |

- Strom 0 `vids` mit Codec `IV32` (Intel Indeo Video 3.2) in `strh` und im BITMAPINFOHEADER, 24 Bit, 25 Bilder/s (`avih` 40.000 µs je Bild). Strom 1 `auds`, WAVE_FORMAT_IMA_ADPCM (0x11), 4 Bit, `wSamplesPerBlock` = 1 + (Blockgröße - 4 x Kanäle) x 2 / Kanäle (2.041 bzw. 1.017). `idx1` zählt genau alle Datenblöcke, Videoblöcke = Bildzahl.
- Jeder Videoblock beginnt mit einem 16-Byte-Bildkopf, dahinter steht bei allen 13.409 Bildern an Byte 16 die Version 32 und an Byte 28 und 30 Höhe und Breite des Films (Lage nach FFmpeg `indeo3.c`, an allen Bildern geprüft).
- Der Ton dekodiert vollständig; seine Länge trifft die Videolänge auf 0,03 s (intro: 436,29 s Ton zu 436,32 s Bild), die Spitzen erreichen fast Vollaussteuerung. Prüffall `ima_adpcm_block` rechnet zwei Schritte von Hand nach der IMA-Tabelle nach.

### Offen: Indeo 3 (Bild)

Das Bild der AVI wird nicht dekodiert, die Ansicht zeigt einen Fortschrittsbalken und gibt den Ton an den Rückruf. Indeo 3 ist ein Vektorquantisierungs-Codec (laut FFmpeg `indeo3.c` und MultimediaWiki, nicht selbst geprüft: YUV-Ebenen in 7 Bit, Unterteilung der Ebenen in Zellen über einen Binärbaum, Zellen mit Deltacodes aus mehreren Codebüchern, Bewegungsvektoren für Zwischenbilder). Der Ablauf ließe sich in einigen hundert Zeilen nachbauen, das Hindernis sind die Codebücher (Deltatabellen): es gibt keine öffentliche Beschreibung mit diesen Tabellen, sie stehen nur im Intel-Codec (`ir32_32.dll`) und in den LGPL-Quellen von FFmpeg (`indeo3data.h`). Abschreiben ist nach den Regeln dieses Repos nicht erlaubt, und ein VfW-Codec darf nicht vorausgesetzt werden.

Plan, Entscheidung durch der Autor:

1. Umwandeln beim Einrichten (Vorschlag): ein Werkzeug `tools/convert-avi.ps1` lässt ein vom Nutzer selbst installiertes ffmpeg die vier AVI aus seiner eigenen Spielkopie in ein einfaches eigenes Format (zum Beispiel 8-Bit-Bilder mit Palette und Lauflängen, oder Smacker-ähnlich) umwandeln; die Engine spielt nur dieses Format. Nichts Fremdes im Repo oder in der Exe, die Original-AVI bleiben unverändert. Nachteil: ein zusätzlicher Schritt beim Einrichten.
2. Eigener Indeo-3-Dekoder, wenn eine lizenzsaubere Quelle der Tabellen gefunden wird (etwa eine veröffentlichte Beschreibung oder eine ausdrückliche Freigabe). Aufwand geschätzt zwei bis drei Arbeitstage mit Abgleich gegen ffmpeg wie bei Smacker.
3. Ohne Bild: Intro als Ton mit Standbild (zum Beispiel Bilder aus `silver2.smk`) überbrücken.

## Wiedergabe in silver.exe

```
silver.exe -data <spiel> -video intro/silver2.smk [-loop]
silver.exe -data <spiel> -video levels/gno/boilarea/boilbelt.smk -loop      (im Raum an der Skriptlage)
silver.exe -data <spiel> -video levels/gno/boilarea/boilbelt.smk -no-room   (allein, mittig)
silver.exe -data <spiel> -video intro/intro.avi                             (Ton, Fortschrittsbalken)
```

- Bilder im Takt der Bildrate aus dem Kopf; liegt die Ansicht zurück, werden die fehlenden Bilder nachdekodiert (Differenzbilder brauchen jedes Vorbild). Mit `-loop` läuft der Film über das Ringbild weiter, ohne Ringbild wird neu begonnen. Ohne `-loop` bleibt das letzte Bild stehen.
- Zwischensequenzen mittig in 640 x 480; die 656 Pixel breiten werden an den Seiten um je 8 Pixel beschnitten (wie das Original das macht, ist offen).
- Raumanimationen: liegt die Datei in einem Raumordner und nennt das Raumskript sie, zeichnet die Ansicht den Raumhintergrund mit einem Ausschnitt um die Animation und die Animation an `SMACKER_X/Y`. Verdeckung von Figuren und die Zusatzsätze sind noch nicht eingebaut (Integration mit `RoomView`).
- Bildbelege (Entwicklungsrechner, im Bilderordner der Karte, je BMP und PNG): `video-silver2-smk`, `video-boat2-smk`, `video-eroom3-smk`, `video-outroa-smk` (Zwischensequenzen), `video-raum-gno-boilarea-boilbelt` (Förderband an 224,144 deckungsgleich im Raum), `video-raum-chains-bigroom8-torch1-ydoppelt` (Y-verdoppelt), `video-intro-avi-platzhalter`.

## Tonschnittstelle

`engine/video/pcm.h`: `PcmBlock` (Spur, Abtastrate, Kanäle, verschränkte 16-Bit-Werte, Zahl der Abtastzeitpunkte, Startzeit im Film) und `PcmCallback = std::function<void(const PcmBlock&)>`. `SmackerDecoder::set_audio_callback` und `AviAudioDecoder::next(cb)` liefern darüber; ohne Rückruf dekodiert Smacker den Ton gar nicht. Der Block gilt nur während des Aufrufs, der Empfänger kopiert ihn in seinen Puffer. Die Ansicht schreibt vorerst nur eine Zusammenfassung ins Log; `engine/audio` (eigener Baustein) muss nur den Rückruf bedienen. Der AVI-Ton wird eine halbe Sekunde vor der Bildzeit dekodiert, damit ein Tonpuffer gefüllt bleibt.

## Belegt, vermutet, offen

Belegt: Smacker-Aufbau, Bäume, Blockarten, Palette und Ringbild an allen 362 Dateien, Bilder pixelgleich mit ffmpeg (361 Dateien); keine Tonspur in den SMK; Y-Verdopplung an torch1/torch2; Lage der Raumanimationen über `SMACKER_X/Y` (Spielvariablen 22/23) in Hintergrundpixeln; Zusatzsätze der Verdeckung liegen auf den Raumanimationen; AVI-Aufbau, Codec Indeo 3.2, IMA-ADPCM-Ton vollständig dekodiert und so lang wie das Bild.

Vermutet: Bilder auf 4 Byte aufgefüllt; Zusatzsätze ersetzen Verdeckungskacheln unter Animationen (je Bild oder für den Endzustand); erstes Bild der Ausreißer zeigt einen anderen Zustand als der Hintergrund.

Offen: Indeo-3-Bild (Plan oben); Bedeutung der weiteren Argumente von `play_2d_anim` (Wiederholen, Merker) und wann das Original welche Animation startet; 38 Raum-SMK ohne Aufruf; Zuordnung Satz zu Bild bei `palace/s_circle`; Darstellung der 656 Pixel breiten Zwischensequenzen im Original; Smacker-Ton an echten Daten (kommt im Spiel nicht vor).
