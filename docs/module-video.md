# Modul Video: Smacker-Filme, AVI, Raumanimationen

Stand 02.12.2026, geprüft an der GOG-Fassung 1.23 deutsch (Build 22789). Meilenstein 7. Code: `re/smacker.h` aus anvil (Smacker-Dekoder, Ziel `anvil::video`), `engine/video/smacker_frame.h` (seine Ausgabe als Bild, Palette und Tonblock der Engine), `engine/video/avi.h/.cpp` (AVI-Leser, IMA ADPCM), `engine/video/jpeg.h/.cpp` (Baseline-JPEG für die gewandelten Filme), `engine/video/converted_video.h/.cpp` (gewandelte AVI finden und Bild für Bild dekodieren), `engine/video/theora_film.h/.cpp` (Bild aus den `.ogv` der GOG-Fassung), `engine/video/video_audio.h/.cpp` (Filmton an `engine/audio`, Filmuhr), `engine/video/room_anim.h/.cpp` (Lage der Raumanimationen aus den Raumskripten), `engine/video/pcm.h` (Tonschnittstelle), Werkzeug `tools/convert_videos.py`, Ansicht `app/video_view.h/.cpp`, Tests `tests/test_video.cpp` (Filter `smacker`, `avi`, `ima`, `room_anim`) und `tests/test_video_convert.cpp` (Filter `video_convert`, `video_audio`).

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
| ffmpeg 7.1.1 (Programm, auf dem Entwicklungsrechner installiert) | einmaliger Abgleich der dekodierten Bilder; Wandeln der 4 AVI beim Einrichten (`tools/convert_videos.py`, ffmpeg des Nutzers) | nur als Werkzeug ausgeführt, nicht Teil der Engine, nichts davon im Repo |
| ITU-T T.81 / ISO/IEC 10918-1 (1992), "Digital compression and coding of continuous-tone still images" | Baseline-JPEG: Marker, DQT, DHT, SOF, SOS, DRI, Huffman-Codes (Anhang C), Dekodierung (F.2.2), Zickzack-Folge (A.6), IDCT-Formel (A.3.3) | öffentliche Norm, Dekoder danach eigenständig geschrieben; Zickzack und IDCT-Konstanten werden aus Regel und Formel berechnet, keine abgeschriebenen Tabellen |
| JFIF 1.02 (Eric Hamilton, C-Cube Microsystems, 1992) | YCbCr-Umrechnung mit voller Spanne | öffentliche Beschreibung |
| OpenDML AVI File Format Extensions 1.02 (Matrox, 1996) | `RIFF AVIX` für Dateien über 1 GB | öffentliche Beschreibung |
## Bestand

| Art | Zahl | Ort |
|---|---|---|
| `.smk` | 362 | 6 Zwischensequenzen unter `intro/` (boat2, boxrlo, eroom3, outroa, silver2, spindown), 356 Raumanimationen in den Raumordnern `levels/<gebiet>/<raum>/` |
| `.avi` | 4 | `intro/`: intro (190 MB), info, out2, outcomp |

`.smg` neben jeder SMK ist ein Zusatz der GOG-Fassung und wird nicht benutzt. Die `.ogv` neben den AVI, ebenfalls von GOG, liefern das Bild der AVI-Filme (Abschnitt "Theora der GOG-Fassung").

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

Der Dekoder liegt in anvil (seit SIL-6593, vorher hier): dort stehen seine Prüfungen an gebauten Filmen (`tests/test_smacker.cpp`), hier die an den echten.

### Befunde an allen 362 Dateien (Test `smacker_all`, `smacker_known`)

- Die dekodierten Bilder sind festgehalten: je Datei Bildzahl und FNV-1a 64 über Palette und Pixel aller Bilder (ohne Ringbild), Tabelle `tests/data/smacker_frames.tsv` aus GOG 1.23 deutsch (Test `smacker_frame_hashes`; mit `SILVER_SMACKER_HASHES=<Datei>` schreibt er die Tabelle neu).

- Nur `SMK2`, kein `SMK4`. Kein Film hat Ton: alle Tongrößen und Tonraten im Kopf sind 0. Die Engine spielt den Raumton also nicht über die Filme.
- Kopf + Tabellen + Bäume + Summe der Bildgrößen ergeben bei allen Dateien genau die Dateigröße. Die unteren 2 Bit der Bildgrößen sind überall 0 (das Schlüsselbild-Flag wird nicht benutzt), die Bildarten tragen nur das Palettenbit (370 Palettenblöcke).
- Alle 21.058 Bilder und die 269 Ringbilder dekodieren; der Videobitstrom jedes Bilds geht bis auf weniger als 32 Bit auf (gemessen mit dem früheren eigenen Dekoder, anvil gibt das nicht aus; vermutet: Bilder auf 4 Byte aufgefüllt). Blöcke: Mono 7,7 Mio., Voll 13,6 Mio., Leer 52,7 Mio., Füllung 2,4 Mio.
- Bildraten: -4166 (24 Bilder/s, 145 Dateien), -7100 (14,1/s, 134), -5555 (18/s, 19), -7142 (11), -6666 (11), -3333 (9), 100 (positiv: 100 ms, 5) und Einzelne. Regel aus dem Wiki: positiv ms je Bild, negativ in 1/100 ms, 0 heißt 10 Bilder/s.
- Maße: alle durch 4 teilbar; Zwischensequenzen 640 x 480 (silver2), 640 x 224 (outroa, spindown), 656 x 240 (boxrlo, eroom3), 224 x 224 (boat2); Raumanimationen von kleinen Teilen (24 x 32) bis 480 x 436.
- Flags: 93 Dateien 0, 267 Dateien 1 (Ringbild), 2 Dateien 5 (`chains/bigroom8/torch1`, `torch2`: Ringbild und Bit 2 "Y-verdoppelt"). Belegt für Bit 2: erst mit verdoppelten Zeilen liegen die Fackeln an der Skriptlage deckungsgleich auf dem Hintergrund (ohne Verdopplung war eine verschobene Lage besser). Bit 1 (Y-verschränkt) kommt nicht vor.
- Ringbild: ein zusätzliches Bild am Ende, Differenz vom letzten zum ersten Bild, damit Schleifen ohne Neustart laufen. In 182 von 269 Dateien ergibt es pixelgleich Bild 0, sonst nur ungefähr (Smacker ist verlustbehaftet, schlechteste Datei 72 % gleiche Pixel). Dass das kein Dekoderfehler ist, zeigt der Abgleich unten: ffmpeg liefert dieselben Ringbilder.
- Abgleich mit ffmpeg 7.1.1 (einmalig, Skript im Scratchpad, über den Hilfsfall `smacker_dump` im Test): alle 361 Dateien außer `outroa.smk` (zu groß als Rohdatei), 19.288 Bilder einschließlich Ringbild, RGB pixelgleich. `outroa.smk` (2.039 Bilder) ist nur über den aufgehenden Bitstrom belegt. Der Abgleich lief mit dem früheren eigenen Dekoder; anvil liefert dieselben Prüfsummen (`smacker_frame_hashes`).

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

### Other releases: MS ADPCM sound (GitHub issue 2)

Checked on 2026-12-20 on the English and Russian GOG releases (build 22789): `info.avi`, `out2.avi`, `outcomp.avi` use IMA ADPCM like the German ones, `intro.avi` uses **Microsoft ADPCM** (WAVE_FORMAT_ADPCM 2; English 44,100 Hz, block 2,048 bytes; Russian 22,050 Hz, block 1,024 bytes; seven standard coefficient pairs). Decoder `decode_ms_adpcm_block` (`engine/video/avi.cpp`), test `ms_adpcm_block`. One-off comparison of the whole sound of both `intro.avi` with ffmpeg 7.1.1: identical byte for byte (38,476,240 bytes of PCM Russian, 76,952,656 bytes English).

The Russian `intro.avi` (10,471 frames) has one broken Indeo frame. ffmpeg drops it with `-fps_mode passthrough`, so the tool converts with `-fps_mode cfr`, which repeats the previous frame and keeps the count.

### Indeo 3 (Bild): nicht dekodiert, stattdessen gewandelt

Indeo 3 ist ein Vektorquantisierungs-Codec (laut FFmpeg `indeo3.c` und MultimediaWiki, nicht selbst geprüft: YUV-Ebenen in 7 Bit, Unterteilung der Ebenen in Zellen über einen Binärbaum, Zellen mit Deltacodes aus mehreren Codebüchern, Bewegungsvektoren für Zwischenbilder). Das Hindernis sind die Codebücher (Deltatabellen): es gibt keine öffentliche Beschreibung mit diesen Tabellen, sie stehen nur im Intel-Codec (`ir32_32.dll`) und in den LGPL-Quellen von FFmpeg (`indeo3data.h`). Abschreiben ist nach den Regeln dieses Repos nicht erlaubt, und ein VfW-Codec darf nicht vorausgesetzt werden.

Entscheidung (02.12.2026): kein Indeo-Dekoder, kein System-Codec. Das Bild kommt aus den `.ogv` der GOG-Fassung (nächster Abschnitt), ohne sie aus einer einmal mit dem ffmpeg des Nutzers gewandelten Fassung.

## Theora der GOG-Fassung

Seit dem 22.12.2026. GOG legt jeden der vier AVI-Filme zusätzlich als Ogg Theora mit Vorbis daneben (`intro/<name>.ogv`, Encoder laut Datei `Lavc57.66.108 libtheora`). Die Engine nimmt daraus nur das Bild (libtheora 1.2.0 und libogg 1.3.6, BSD-3-Clause), der Ton bleibt der des AVI. Damit braucht eine GOG-Fassung weder ffmpeg noch eine Wandlung. Reihenfolge je Film: `.ogv`, sonst die gewandelte Fassung, sonst Platzhalter; `-video-dir` verlangt die gewandelte Fassung aus diesem Ordner. Genommen wird die `.ogv` nur mit den Maßen und der Bildzahl des AVI.

Belegt an den Dateien:

| Fassung | Befund |
|---|---|
| deutsch, russisch, englisch | alle 4 `.ogv` vorhanden, Maße wie das AVI, 25 Bilder/s, Bildzahl laut letzter Granule-Position wie im AVI (deutsch 10.908, 185, 1.433, 883; englisches Intro 10.907, russisches 10.471) und je Bild genau ein Paket (ein wiederholtes Bild ist ein leeres Paket) |
| deutsch | Test `video_theora_files`: Feldmittel in 7 Bildern höchstens 3 vom Indeo-Original (dieselben Referenzwerte wie für die gewandelte Fassung). Einmalig mit ffmpeg: PSNR gegen das Indeo-Original 45 bis 53 dB im Mittel, die eigene MJPEG-Wandlung liegt bei 37 bis 44 dB |
| deutsch, in `silver.exe -shell -playintro` | Logo und Intro laufen mit Ton (`Filmton ... 0 Aussetzer`), 2,6 bis 3,3 ms je Bild auf dem Entwicklungsrechner |

Selbst gebauter Clip `tests/data/three_colors.ogv` (3 Bilder, 36 x 20, Test `video_theora_clip`) prüft Ausschnitt, Farbe, Zurückspringen und kaputte Dateien ohne Spieldaten.

Grenzen: Jedes Bild braucht alle davor, Zurückspringen beginnt von vorn. Gezählt wird ein Paket je Bild; eine Datei, die wiederholte Bilder ganz weglässt (ffmpeg 7 tut das), liefe voraus, die GOG-Dateien tun das nicht. Farbe wird aus 4:2:0 durch Wiederholen hochgerechnet (BT.601, Videopegel). Nicht gemessen: Dekodierzeit auf XP.

## Gewandelte Filme

Für Fassungen ohne `.ogv`.

### Wahl des Formats (belegt am Intro)

Probe: 20 s des Intros ab 60 s (500 Bilder), ffmpeg 7.1.1 auf dem Entwicklungsrechner, PSNR in RGB gegen das von ffmpeg dekodierte Indeo-Original (Filter `psnr`), Skript im Scratchpad.

| Fassung | Größe für 20 s | PSNR (Mittel) | Zeit zum Wandeln |
|---|---|---|---|
| MJPEG `-q:v 2`, 4:2:0 | 14,4 MB | 40,1 dB | unter 1 s |
| MJPEG `-q:v 3`, 4:2:0 | 10,4 MB | 38,4 dB | unter 1 s |
| MJPEG `-q:v 5`, 4:2:0 | 6,8 MB | 36,3 dB | unter 1 s |
| Cinepak (ffmpeg-Encoder, Vorgaben) | 15,8 MB | 35,7 dB | 274 s (0,55 s je Bild; das ganze Intro wäre rund 100 min) |

Gewählt: **AVI mit Motion-JPEG (`MJPG`), YCbCr 4:2:0 volle Spanne (`yuvj420p`), Quantisierer 3, Ton unverändert kopiert** (`-c:a copy`, IMA ADPCM wie im Original).

- Cinepak ist hier schlechter und größer, und der Encoder von ffmpeg braucht für das Intro über eine Stunde. MJPEG ist in jeder Hinsicht besser.
- Baseline-JPEG ist durch eine öffentliche Norm vollständig beschrieben (T.81), der Dekoder ist eigenständig in rund 450 Zeilen geschrieben und braucht keine fremden Tabellen. Jedes Bild ist ein Schlüsselbild: Springen kostet nichts.
- 4:2:0 verliert nichts gegenüber dem Original: Indeo 3 speichert die Farbe ohnehin nur in jedem vierten Punkt je Richtung (YVU9, laut FFmpeg `indeo3.c`, vermutet).
- Quantisierer 3 statt 2: 38,4 dB ist auf dem Bildschirm nicht vom Original zu unterscheiden (Bildbelege unten), und die Dateien werden nicht größer als die Originale.
- Ton kopieren statt neu kodieren: kein zweiter Verlust, der vorhandene IMA-Dekoder liest ihn, und der Test kann ihn Wert für Wert gegen das Original prüfen.

### Werkzeug `tools/convert_videos.py` (Anleitung)

```
uv run --no-project python -I tools/convert_videos.py [--game <spiel>] [--ffmpeg <ffmpeg.exe>] [--target <ordner>] [--quality 3] [--force]
```

1. ffmpeg installieren (geprüft mit 7.1.1; nötig sind der Indeo-3-Dekoder und der MJPEG-Encoder, die jede vollständige Ausgabe hat). Gesucht wird in dieser Reihenfolge: `--ffmpeg`, `ffmpeg` in `.local/machine.json`, `ffmpeg` im PATH. `ffprobe` daneben wird für die Prüfung benutzt, wenn es da ist.
2. Werkzeug starten. Spielverzeichnis aus `--game`, sonst `game_dir` in `.local/machine.json`. Ziel aus `--target`, sonst `video_dir` in `.local/machine.json`, sonst `<spiel>/silver/intro/re-silver/`. Die Originale bleiben unverändert.
3. Je Film: wandeln nach `<name>.avi.part`, prüfen, dann umbenennen. Prüfung: RIFF/AVI mit `MJPG` im Kopf; mit ffprobe Codec `mjpeg`, Maße und Bildzahl wie das Original, Tonstrom mit demselben Codec und derselben Zahl an Tonblöcken; ohne ffprobe dekodiert ffmpeg die Datei einmal und darf keinen Fehler melden. Schlägt etwas fehl, bleibt keine halbe Datei liegen.
4. Erneuter Aufruf: fertige Dateien, die die Prüfung bestehen, werden übersprungen; `--force` wandelt neu.
5. `silver.exe -video intro/intro.avi` nimmt die gewandelte Fassung von selbst, wenn sie unter `intro/re-silver/` liegt; ein anderer Ordner braucht `-video-dir <ordner>`. Fehlt sie oder passt sie nicht zum Original (Bildzahl, Maße), läuft die alte Ansicht mit Ton und Fortschrittsbalken.

Russisches `intro.avi` (GOG 1.23): ein Indeo-Bild ist kaputt, ffmpeg meldet `Mode 0: RLE code F9 is not allowed at the current line` und `Error submitting packet to decoder`, wiederholt mit `-fps_mode cfr` das Bild davor und endet mit 0; die Kopie hat alle 10.471 Bilder und 9.505 Tonblöcke (nachgestellt am 22.12.2026 mit ffmpeg 7.1.1 und 9.1, Windows PowerShell 5.1.26100 und PowerShell 7). Windows PowerShell 5.1 brach das Werkzeug vorher bei der ersten dieser Zeilen ab (`NativeCommandError`, halbe `.part`-Datei), sobald die Fehlerausgabe umgeleitet war (`2>&1`): unter `$ErrorActionPreference = "Stop"` wird dort jede Fehlerzeile eines Programms zum Abbruch. Ob das der Fehler des Testers aus GitHub-Issue 2 ist, ist nicht belegt. Die Meldungen des Werkzeugs sind englisch.

Ergebnis auf dem Entwicklungsrechner (alle 4 Filme in wenigen Sekunden, das Intro allein 1,7 s mit 32 Fäden; zweimal gewandelt ergibt dieselbe Datei bis aufs Byte):

| Film | Original | gewandelt |
|---|---|---|
| intro | 190,4 MB | 184,1 MB |
| info | 1,4 MB | 2,6 MB |
| out2 | 23,3 MB | 28,1 MB |
| outcomp | 13,1 MB | 16,0 MB |

Die gewandelten Dateien gehören wie alle Spieldaten nicht ins Repo.

### Dekoder `engine/video/jpeg`

Nach T.81 eigenständig geschrieben: SOF0/SOF1 mit 8 Bit, 1 oder 3 Komponenten, Abtastfaktoren 1, 2 und 4, DQT in 8 und 16 Bit, DHT (mehrere Tabellen je Segment), DRI und RSTn, verschachtelte und einzelne Scans, Füll- und Stopfbytes. Huffman über eine Suchtabelle für Codes bis 9 Bit, längere nach dem DECODE-Ablauf aus F.2.2.3. IDCT getrennt in Spalten und Zeilen, je 1-D mit Gerade/Ungerade-Zerlegung (22 Multiplikationen statt 64) in 13-Bit-Festkomma, Konstanten aus der Formel berechnet; Spalten und Zeilen nur mit DC-Wert werden abgekürzt. Farbe nach JFIF, Unterabtastung durch Wiederholen (nächster Nachbar). Abgelehnt mit Meldung: progressiv, arithmetisch, verlustfrei, 12 Bit, Bilder ohne Huffman-Tabelle (die Standardtabellen aus Anhang K sind nicht eingebaut, ffmpeg schreibt DHT in jedes Bild). `MjpegAvi` (`converted_video.h`) liest die gewandelte AVI über den vorhandenen AVI-Leser (jetzt auch mit OpenDML-`AVIX`, falls eine Wandlung mit höherer Qualität 1 GB überschreitet) und dekodiert Bild i auf Anfrage; ein leerer Videoblock zeigt das letzte Bild davor.

### Belegt (Test `video_convert_*`, gewandelte Dateien auf dem Entwicklungsrechner)

- Selbst gebaute JPEG im Test (eigener kleiner Schreiber mit Huffman-Codes nach Anhang C): Graubild nur DC ergibt genau 138 (DC 40 x Quantisierer 2 / 8 + 128); mit AC-Werten höchstens 1 Abweichung von der IDCT-Formel in double; Farbbild 32 x 16 in 4:2:0 mit zwei MCU, Restart-Intervall 1, ZRL-Läufen, zwei Huffman-Tabellen in einem Segment und einer 16-Bit-Quantisierungstabelle höchstens 2 Abweichung je Farbkanal von Formel plus JFIF-Umrechnung, zweite MCU nach RST0 gleich der ersten. Progressiv, fehlendes SOI und fehlende Huffman-Tabelle werden abgelehnt.
- Alle 4 gewandelten Filme: `MJPG`, Maße und Bildzahl wie das Original (10.908, 185, 1.433, 883), 25 Bilder/s, 3 Komponenten mit Y 2 x 2 und Cb/Cr 1 x 1; alle 13.409 Bilder dekodieren, im Mittel 1,1 bis 1,6 ms je Bild (Entwicklungsrechner, Release).
- Ton: IMA ADPCM wie im Original, alle Abtastwerte gleich (FNV-1a über den ganzen Strom: intro 19.240.507, info 162.720, out2 2.526.758, outcomp 1.557.283 Abtastpunkte). ffmpeg legt einen Tonblock je AVI-Block ab (intro 9.427 statt 437 Blöcke), der Leser kommt mit beidem zurecht.
- Gegen das Indeo-Original: Mittelwerte von 4 x 2 Feldern je Kanal in 7 Bildern (intro 75, 2.500, 5.454, 10.800, info 92, out2 716, outcomp 441), Vergleichswerte einmalig von ffmpeg aus dem Original gerechnet und im Test festgehalten: höchstens 3 Abweichung (der Test erlaubt 4, damit andere Qualitätsstufen durchgehen).
- Einmaliger Abgleich mit ffmpeg (Hilfsfall `video_convert_dump`, Skript im Scratchpad, nicht im Test), dieselben 7 Bilder: eigener Dekoder gegen ffmpeg-Dekoder der gewandelten Datei 49 bis 52 dB (mittlere Abweichung 0,3 bis 0,7, höchstens 4); gegen ffmpeg mit Farbe ebenfalls aus dem nächsten Nachbarn 53 bis 56 dB (info 72 dB). Der Rest ist Rundung der IDCT. Eigener Dekoder gegen Indeo-Original 37,4 bis 43,7 dB, ffmpeg-Dekoder gegen Indeo-Original 38,1 bis 43,7 dB: der Unterschied von bis zu 1 dB kommt aus der Farbe, die ffmpeg weich hochrechnet und die Engine wiederholt.

Ohne gewandelte Dateien überspringen `video_convert_files` und `video_convert_reference` mit Hinweis; die übrigen Fälle laufen immer und brauchen kein ffmpeg. `avi_headers` zählt nur die Originale direkt unter `silver/intro` (sonst fände `GameData::find("avi")` mit gewandelter Fassung 8 statt 4 Dateien und prüfte die MJPEG-Kopien als Indeo). Belegt: die ganze Testsammlung ist mit und ohne Ordner `intro/re-silver` grün (zweiter Lauf mit vorübergehend umbenanntem Ordner).

## Filmton und Uhr

`engine/video/video_audio.h`: `VideoAudio` nimmt die `PcmBlock` der Dekoder an (Rückruf `callback()`), legt beim ersten Block eine `re::PcmFeed` (`re/pcm_feed.h` in anvil, Tonquelle, in die ein anderer Faden nachschiebt) mit dessen Rate und Kanälen an und startet sie im Mischer als Stimme der neuen Kategorie `SoundCategory::Film` (eigene Lautstärke). Weitere Spuren oder ein anderes Format werden verworfen und gezählt. `finish()` schließt die Quelle; die Stimme endet nach dem letzten Wert.

- Der Mischer (`re::Mixer`) zieht aus der Quelle wie aus einem Stream, mit derselben linearen Umrechnung der Abtastrate. Ist sie leer, aber offen, bleibt die Stimme stumm stehen (Aussetzer werden gezählt) und setzt mit dem nächsten Block nahtlos fort. Die Lage, bis zu der gemischt ist, meldet er an die Quelle zurück.
- Filmuhr: läuft Ton, ist die Filmzeit = gemischte Abtastpunkte / Rate - Vorlauf des Ausgabepuffers (`AudioDevice::latency_seconds()`, 120 ms mit DirectSound, 0 ohne Ausgabe). Ohne Ton oder nach dem Tonende läuft sie mit der Wanduhr ab der letzten Tonlage weiter, ohne zu springen; sie steigt nie ab. Ohne Soundkarte mischt `AudioDevice` still im Takt der Uhr, die Filmuhr funktioniert also auch dann.
- AVI: die Ansicht dekodiert den Ton eine halbe Sekunde vor der Filmzeit und übergibt ihn, das Bild folgt der Filmuhr. Mit `-video-start s` springt sie (Ton wird bis dahin ohne Ausgabe überlesen).
- Smacker: der Ton steckt in jedem Bild und lässt sich ohne zweiten Dekoder nicht vorausdekodieren, deshalb läuft das Bild dort nach der Wanduhr und der Ton geht nur mit. Kein Smacker-Film von Silver hat Ton (oben), der Weg ist nur im Test mit selbst gebauten Blöcken geprüft, nicht mit echten Dateien.

Belegt im Test `video_audio_bridge` (Mischer ohne Gerät): Werte gehen bei gleicher Rate unverändert durch; die Uhr ist gemischte Punkte / Rate; eine leere Quelle gibt Stille, zählt einen Aussetzer, die Uhr steht; Nachschub setzt nahtlos fort; fremde Spur verworfen; nach `finish()` endet die Stimme mit dem letzten Wert und die Uhr läuft frei weiter; 0,1 s mit 22050 Hz ergeben 4.410 Ausgabepunkte; Kategorie Film mit eigener Lautstärke; Vorlauf wird abgezogen.

Belegt in silver.exe (Entwicklungsrechner, DirectSound): 20 s Intro ab Anfang, Log `Filmton: 20.41 s übergeben, 20.01 s gemischt, 0 Aussetzer`, `Ton: 20.0 s ausgegeben, 0 Aussetzer, 0 begrenzte Werte`, 487 Bilder dekodiert. Angehört wurde nichts; ob Bild und Ton für das Auge synchron sind, ist nur über die Rechnung belegt, nicht angesehen.

Im Spielablauf (Start, Filme aus Skripten) spielt der Filmton seit dem 22.12.2026 über das Tongerät des Spiels (Karte 5575, `app/game_shell.cpp`); vorher waren Filme dort stumm. Ein AVI beendet Musik und Stimmen des Raums (vermutet, das Original wurde nicht beobachtet). In festen Schritten (`-input`, `-shot-tick`) folgt das Bild den Logiktakten, sonst der Tonuhr.

## Wiedergabe in silver.exe

```
silver.exe -data <spiel> -video intro/silver2.smk [-loop]
silver.exe -data <spiel> -video levels/gno/boilarea/boilbelt.smk -loop      (im Raum an der Skriptlage)
silver.exe -data <spiel> -video levels/gno/boilarea/boilbelt.smk -no-room   (allein, mittig)
silver.exe -data <spiel> -video intro/intro.avi                             (gewandelte Fassung mit Bild und Ton)
silver.exe -data <spiel> -video intro/intro.avi -video-start 218            (ab 218 s, für Bildbelege)
silver.exe -data <spiel> -video intro/intro.avi -video-dir <ordner>         (gewandelte Fassung aus eigenem Ordner)
```

- Bilder im Takt der Bildrate aus dem Kopf; liegt die Ansicht zurück, werden die fehlenden Bilder nachdekodiert (Differenzbilder brauchen jedes Vorbild). Mit `-loop` läuft der Film über das Ringbild weiter, ohne Ringbild wird neu begonnen. Ohne `-loop` bleibt das letzte Bild stehen.
- Zwischensequenzen mittig in 640 x 480; die 656 Pixel breiten werden an den Seiten um je 8 Pixel beschnitten (wie das Original das macht, ist offen).
- Raumanimationen: liegt die Datei in einem Raumordner und nennt das Raumskript sie, zeichnet die Ansicht den Raumhintergrund mit einem Ausschnitt um die Animation und die Animation an `SMACKER_X/Y`. Verdeckung von Figuren und die Zusatzsätze sind noch nicht eingebaut (Integration mit `RoomView`).
- Bildbelege (Entwicklungsrechner, im Bilderordner der Karte, je BMP und PNG): `video-silver2-smk`, `video-boat2-smk`, `video-eroom3-smk`, `video-outroa-smk` (Zwischensequenzen), `video-raum-gno-boilarea-boilbelt` (Förderband an 224,144 deckungsgleich im Raum), `video-raum-chains-bigroom8-torch1-ydoppelt` (Y-verdoppelt), `video-intro-avi-platzhalter`.
- AVI mit gewandelter Fassung: Bild mittig, Ton über `engine/audio` (Abschnitt "Filmton und Uhr"). Ohne gewandelte Fassung oder wenn sie nicht zum Original passt: Ton mit Fortschrittsbalken wie bisher (das Log nennt den Grund). Ohne `-loop` bleibt das letzte Bild stehen, mit `-loop` beginnen Bild und Ton von vorn.
- Bildbelege gewandelte Filme (Entwicklungsrechner, Bilderordner der Karte, Vorsilbe `video2-`, je BMP und PNG aus silver.exe): `video2-intro-anfang-3s`, `video2-intro-mitte-218s`, `video2-intro-ende-425s`, `video2-info-3s`, `video2-out2-28s`, `video2-outcomp-17s`, `video2-intro-ohne-wandlung` (Rückfall auf den Balken). Vorher/nachher (nur PNG): `video2-intro-bild75-original-indeo-ffmpeg` und `video2-intro-bild5454-original-indeo-ffmpeg` (ffmpeg aus dem Indeo-Original) neben `video2-intro-bild75-eigen-mjpeg` und `video2-intro-bild5454-eigen-mjpeg` (eigener Dekoder, gewandelte Fassung). Selbst angesehen: keine Blockränder oder Farbsäume erkennbar, die Bildpaare sind mit bloßem Auge nicht zu unterscheiden.

## Tonschnittstelle

`engine/video/pcm.h`: `PcmBlock` (Spur, Abtastrate, Kanäle, verschränkte 16-Bit-Werte, Zahl der Abtastzeitpunkte, Startzeit im Film) und `PcmCallback = std::function<void(const PcmBlock&)>`. `SmackerDecoder::set_audio_callback` und `AviAudioDecoder::next(cb)` liefern darüber; ohne Rückruf dekodiert Smacker den Ton gar nicht. Der Block gilt nur während des Aufrufs, der Empfänger kopiert ihn in seinen Puffer. Die Ansicht gibt die Blöcke über `VideoAudio` (Abschnitt "Filmton und Uhr") an `engine/audio` und schreibt eine Zusammenfassung ins Log. Der AVI-Ton wird eine halbe Sekunde vor der Bildzeit dekodiert, damit die Tonquelle gefüllt bleibt.

Schnittstelle für andere Bausteine (Zwischensequenzen im Spielablauf):

```cpp
#include "video/converted_video.h"
#include "video/video_audio.h"

const std::string conv = converted_video_path(data, "intro/intro.avi");   // <spiel>/silver/intro/re-silver/intro.avi
MappedFile file(conv);                                                     // vorher file_exists(conv) prüfen
MjpegAvi film(file.view());                                               // wirft, wenn nicht MJPG
const AviStream& ts = film.avi().streams[size_t(film.audio_stream())];
AviAudioDecoder ton(file.view(), ts, film.audio_stream());
VideoAudio bruecke(audio_device.mixer(), audio_device.latency_seconds());  // Kategorie Film
// je Takt:
const double t = bruecke.clock(wanduhr);                                  // Uhr am Ton, sonst Wanduhr
while (ton.frames_done() < (t + 0.5) * ts.sample_rate && ton.next(bruecke.callback())) {}
const std::vector<uint32_t>& bild = film.frame(size_t(t * film.frames_per_second()));  // 0x00RRGGBB
// Tonende: bruecke.finish();  Optionsmenü: audio_device.set_category_volume(SoundCategory::Film, v)
```

## Belegt, vermutet, offen

Belegt: Smacker-Aufbau, Bäume, Blockarten, Palette und Ringbild an allen 362 Dateien, Bilder pixelgleich mit ffmpeg (361 Dateien); keine Tonspur in den SMK; Y-Verdopplung an torch1/torch2; Lage der Raumanimationen über `SMACKER_X/Y` (Spielvariablen 22/23) in Hintergrundpixeln; Zusatzsätze der Verdeckung liegen auf den Raumanimationen; AVI-Aufbau, Codec Indeo 3.2, IMA-ADPCM-Ton vollständig dekodiert und so lang wie das Bild; gewandelte Filme (MJPEG): Bildzahl und Maße wie das Original, alle Bilder dekodierbar, Ton Wert für Wert gleich dem Original, Feldmittel wie das Indeo-Original; eigener JPEG-Dekoder gegen selbst gebaute Bilder und gegen ffmpeg (53 bis 56 dB bei gleicher Farbhochrechnung); Tonbrücke und Filmuhr am Mischer ohne Gerät; 20 s Intro in silver.exe ohne Aussetzer.

Vermutet: Bilder auf 4 Byte aufgefüllt; Indeo 3 speichert Farbe in 4:1:0 (YVU9), 4:2:0 verliert also nichts; Zusatzsätze ersetzen Verdeckungskacheln unter Animationen (je Bild oder für den Endzustand); erstes Bild der Ausreißer zeigt einen anderen Zustand als der Hintergrund.

Offen: Hörprobe und Ansehen der Synchronität (Bild zu Ton ist nur gerechnet); Lauf auf dem XP-Testrechner (Dekodierzeit je Bild dort; auf dem Entwicklungsrechner 1,1 bis 1,9 ms); ob das Original die AVI wie hier mittig in 640 x 480 mit schwarzen Rändern zeigt; weiches Hochrechnen der Farbe (brächte bis 1 dB); Smacker-Ton mit Uhr am Ton (bräuchte Vorausdekodieren); Bedeutung der weiteren Argumente von `play_2d_anim` (Wiederholen, Merker) und wann das Original welche Animation startet; 38 Raum-SMK ohne Aufruf; Zuordnung Satz zu Bild bei `palace/s_circle`; Darstellung der 656 Pixel breiten Zwischensequenzen im Original; Smacker-Ton an echten Daten (kommt im Spiel nicht vor).
