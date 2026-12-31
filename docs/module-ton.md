# Modul Ton: WAV, Mischer, DirectSound, Tontabelle (Meilenstein 6)

Stand 02.12.2026, GOG-Fassung 1.23 deutsch (Build 22789). Code: `engine/audio/`, Ansicht `app/audio_preview.h/.cpp`, Test `tests/test_audio.cpp` (Filter `audio_`). Eigene Ausgabe über DirectSound 8, kein Code aus der Original-Exe, keine fremde Bibliothek.

"Belegt" heißt: an allen betroffenen Dateien geprüft und im Test festgehalten. "Vermutet" heißt: Deutung ohne Gegenprobe. "Offen" heißt: gelesen, Bedeutung unbekannt.

## Herkunft

- Aufbau von WAV-Leser und Mischer (heute `re/wave.h` und `re/mixer.h` in anvil), `audio_device`, Sperre und COM-Zeiger aus der Gruntz-Engine desselben Autors (`re-gruntz/engine/audio/`, nur gelesen, dort nichts geändert), angepasst: lose WAV-Dateien statt Archiv, IMA-ADPCM, Streaming langer Dateien, Kategorien mit eigener Lautstärke, Musik aus zwei Teilen, Mischrate 44100 Hz.
- RIFF/WAVE nach der öffentlichen Microsoft-Beschreibung (Multimedia Programming Interface and Data Specifications 1.0, 1991), IMA-ADPCM nach der IMA-Empfehlung von 1992 (Schritt- und Indextabellen) mit dem Blockaufbau von Microsoft (Kennung 0x11).
- Namen der Skriptfunktionen 162, 189, 200 und die Aufteilung von `sfxdefs.sct` in Tonsätze aus silver-reversing-sct (`docs/catalog/sound.md`, `functions.md`, `out/sfxdefs.tsct`; ohne Lizenz, nur gelesen, nichts übernommen). Die Tabelle selbst liest die Engine aus der Spieldatei.
- Gegenprobe für den IMA-Dekoder: CPython 3.12 `audioop.adpcm2lin` (fremde Umsetzung derselben IMA-Rechnung, einmalig mit `uv run --no-project --python 3.12 python -I` über ein Skript im Scratchpad gerechnet, Prüfsummen stehen im Test).

## Bestand (belegt, `audio_wav_all`)

3.231 WAV: 1.032 unter `silver/sound/`, 2.199 in 122 Raumordnern `silver/levels/<gebiet>/<raum>/`, keine unter `chars/`. Neben jeder WAV liegt eine `.ogg` gleichen Namens (Zusatz der GOG-Fassung), die die Engine nicht nutzt. Keine MIDI-, XMI- oder MP3-Dateien, keine CD-Audio-Spuren: die Musik liegt als WAV unter `sound/` (siehe unten).

| Format | Anzahl |
|---|---|
| IMA-ADPCM 4 Bit mono 44100 Hz | 2.137 |
| IMA-ADPCM 4 Bit mono 22050 Hz | 1.000 |
| IMA-ADPCM 4 Bit stereo 44100 Hz | 47 |
| IMA-ADPCM 4 Bit stereo 22050 Hz | 1 (`sound/march.wav`) |
| IMA-ADPCM 4 Bit mono 11025 Hz | 1 (`sound/hgull3.wav`) |
| PCM 16 Bit mono 22050 Hz | 42 |
| PCM 16 Bit stereo 22050 Hz | 2 |
| PCM 16 Bit mono 44100 Hz | 1 |

- Kein 8-Bit-PCM, kein MS-ADPCM (Kennung 2), keine anderen Kennungen. Alle PCM-Dateien liegen unter `sound/` (einmalig mit Python gezählt).
- IMA-Blöcke: 1.024 Byte mono und 2.048 Byte stereo bei 44100 Hz (2.041 Abtastpunkte je Block), 512 und 1.024 Byte bei 22050 Hz (1.017), 256 Byte bei 11025 Hz (505). Der fmt-Zusatz (2 Byte) nennt genau diese Zahl, der Leser prüft sie gegen die Blockgröße.
- Jede IMA-Datei hat einen fact-Block. Bei 3.097 ist er kleiner als das, was die Blöcke ergeben (der letzte Block ist nur teilweise benutzt), bei 89 gleich, nie größer. Der Leser nimmt den fact-Wert als Länge.
- Blockfolgen: `fmt fact data` (2.719), dazu `LIST` (420), `smpl` (6), beides (41); PCM: `fmt data` mit `LIST` und/oder `smpl`. Die `LIST`-Blöcke sind `INFO` mit Bearbeitungswerkzeug (Sound Forge 4.0 und 4.5), Bearbeiter und Datum (1996 bis 1999), ohne Bedeutung für das Spiel.
- 70 Dateien haben einen `smpl`-Block, 18 davon mit einer Schleife, alle mit Beginn 0 und Ende nahe dem Dateiende.
- Russische GOG-Fassung (22.12.2026, Karte 5575): `levels/verdante/exbarrac/vftnm1.wav` hat einen nie abgeschlossenen Kopf (RIFF-Länge 0, data-Länge 0), dahinter liegen 117 volle IMA-Blöcke, der fact-Wert passt. Der Leser nimmt dann alles bis zum Dateiende (Test `wave_unfinished_header` in anvil). Ob das Original die Zeile abspielt, ist nicht beobachtet.
- Zusammen 16.306 s, davon 3.543 s Stereo mit 44100 Hz (die Musik). Längste Datei `sound/credits.wav` mit 308,9 s.
- 0xcdcdcdcd als Füllung hinter Zeichenketten in `sfxdefs.sct` (unten) ist das Füllmuster des Debug-Heaps von Visual C++; die Skripte wurden vermutet mit einem Debug-Werkzeug übersetzt.

`levels/chains/level.snd`, `levels/monarea/level.snd`, `levels/winter/level.snd` sind dieselben 172 Byte Text: `TEST_A.DSF` bis `TEST_D.DSF`, `12`, dann `S001_000` bis `S006_002`. DSF-Dateien gibt es nicht. Vermutet ein Rest eines Entwicklungswerkzeugs, offen.

## Dekoder

Der WAV-Leser ist `re/wave.h` aus anvil (Ziel `anvil::audio`, aus dem Leser dieser Engine entstanden). Gegenüber dem früheren eigenen Leser: ein IMA-Schrittindex über 88 im Blockkopf wird auf 88 begrenzt statt abgelehnt, Raten von 1000 bis 192000 Hz gelten, ein zu langer `data`-Block wird auf das Dateiende gekürzt. `re::WaveInfo::parse` liest den Kopf ohne Kopie, `WaveDecoder` dekodiert fortlaufend (`read`, `seek`), `decode_wave` dekodiert ganz zu `SoundClip` (16 Bit verschränkt).

Belegt:

- Alle 3.231 Dateien lesbar und ganz dekodierbar, jede mit genau so vielen Abtastpunkten wie angegeben; kein IMA-Schrittindex über 88 im Blockkopf.
- Stückweises Lesen in wechselnden Längen und ein Sprung ergeben dieselben Proben wie das Dekodieren am Stück (147 Dateien: jede 25. und alle über 60 s).
- Ein Block von Hand nachgerechnet (Werte 0, 11, -19, -15, -18) und fünf echte Dateien (mono und stereo, 11025, 22050 und 44100 Hz, darunter `sound/gno.wav` mit 3,9 Mio. Abtastpunkten) gleich CPython `audioop`: FNV-1a über alle Proben stimmt.

## Mischer und Ausgabe

| Datei | Inhalt |
|---|---|
| `re/wave.h` (anvil) | `WaveInfo`, `WaveDecoder`, `decode_ima_block`, `decode_wave`, `encode_wav` (Prüfdateien) |
| `re/mixer.h` (anvil) | `re::Mixer`: 16 Bit Stereo, Lautstärke, lineares Panorama, Schleife, lineare Umrechnung der Abtastrate, Kategorien als Zahl mit eigener Lautstärke, Gesamtlautstärke, Begrenzung mit Zähler. Kurze Töne als `SoundClip`, lange als `re::WaveStream` (beim Mischen dekodiert). Vorspann plus Schleife unter einer Kennung. Kennt kein Gerät, fadensicher |
| `sound_category.h` | Kategorien `Effects`, `Speech`, `Music`, `Film` und `mixer_config()`: 44100 Hz, bis 48 Stimmen, nur Effekte weichen, angehalten werden Effekte und Sprache |
| `audio_device.h/.cpp` | `AudioDevice`: Ausgabe über `re::AudioOutput` aus anvil (Windows: DirectSound 8, Ringpuffer 500 ms, eigener Faden füllt alle 10 ms rund 120 ms voraus; sonst SDL2). Effekte unter 256 KB (unter `sound/` alle bis auf 54 Dateien) werden einmal dekodiert und zwischengespeichert, Sprache, Musik und größere Dateien aus der eingeblendeten Datei gestreamt (`MappedFile`). Ohne Soundkarte still weiter (Faden mischt im Takt der Uhr in einen Wegwerfpuffer) |
| `sound_table.h/.cpp` | Tontabelle aus `sound/sfxdefs.sct`, Pfade für Töne, Musik, Sprache |
| `re/lock.h`, `re/com_ptr.h` (anvil) | `re::Lock`/`re::LockGuard` (XP-tauglich), besitzender `re::ComPtr` |

44100 Hz als Mischrate, weil 2.185 der 3.231 Dateien so vorliegen, darunter alle Musik und 2.108 der 2.199 Raum-WAV (die übrigen 91: IMA mono 22050 Hz; einmalig mit Python gezählt). Wie das Original mischt (Panorama, Lautstärkekurve, Zahl der Stimmen), ist nicht untersucht.

Belegt in anvil (`tests/test_mixer.cpp`): Summe, Begrenzung, Schleife, Panorama, Umrechnung der Abtastrate, Vorspann dann Schleife. Belegt hier (`audio_mixer`, `audio_stream_vs_clip`): Anhalten lässt nur Musik und Film laufen; derselbe Ton mit Kategorielautstärke 100 und 50 hat Spitzen von 20000 und 10000; bei 48 Stimmen weicht der älteste Effekt ohne Schleife. Dieselbe Datei als Stream und als ganz dekodierter Ton gemischt ergibt bitgleich dieselbe Ausgabe (fünf Dateien, mit Umrechnung 11025 und 22050 Hz, Stereo, Schleife über mehrere Durchläufe, gemischt in unregelmäßigen Stücken wie im Gerätefaden). `sound/verdante.wav` streamt 5 s aus der eingeblendeten Datei.

Gerätepfad auf dem Entwicklungsrechner (Windows 11) kurz geprüft: `silver.exe -music rainpt1 -sound sound/hoot.wav -quit 3` öffnet DirectSound mit 44100 Hz und schreibt 3,0 s ohne Aussetzer (Log `Ton: 3.0 s ausgegeben, 0 Aussetzer, 0 begrenzte Werte`), Rückgabe 0. Fehlende Dateien (`-music havenpt1`, `-sound sound/nichtda.wav`) erscheinen einmal im Log, das Programm läuft weiter. Angehört wurde nichts. `dumpbin /imports silver.exe` zeigt zusätzlich nur `DSOUND.dll`, auf XP SP3 vorhanden; winmm wird nicht gebraucht.

## Tonnummern: `sound/sfxdefs.sct` (belegt, `audio_sound_table`)

Die Raumskripte spielen Geräusche über Nummern: Funktion 189 (`load_sound_set`, Satz) lädt einen Satz, Funktion 162 (`play_loaded_sound`: Tonnummer, Modus 0 einmal oder -1 Schleife, Satz, Ort) spielt daraus (Namen und Argumentdeutung nach silver-sct). Die Sätze stehen in `sound/sfxdefs.sct`, das der vorhandene Skriptleser (`engine/assets/script`) liest:

- Skript 0 setzt genau drei Spielvariablen: Nr. 14 auf die Satzliste, Nr. 65 auf die Zahl 252, Nr. 66 auf eine zweite Liste (in silver-sct `SOUND_EVENT_LIST`, `max_general_char_sound_events`, `override_sound_event_list`).
- Satzliste: Zeiger auf 85 Sätze (Nummer 0 bis 84), Satz 10 und 13 sind leer. Satz: Zeiger auf Einträge. Listen enden mit einem Wort 0, das die Verweistabelle nicht als Zeiger führt; Zeiger auf Datenwort 0 kommen vor (Satz 0 zeigt einmal auf den Eintrag "BLANK" an Wort 0, im Test über die Länge von Satz 0 geprüft), deshalb entscheidet die Verweistabelle.
- Eintrag: Gruppen zu 6 Wörtern bis -1: Bild, Zeiger auf den Dateinamen, 0, Wert 3, Wert 4, Wert 5. Beginnt der Eintrag mit `-3, n, 0, 0, 0, 0`, folgen genau n Gruppen (117 Einträge). Statt -1 kann `-7, -n` den Eintrag beenden, n ist dann immer die Zahl der Gruppen (11 Einträge, Flügelschläge, Schritte, Huschen).
- Satz 0 hat 251 Einträge (Bewegungsgeräusche der Figuren: Schritte "thud" bei Bild 35 und 44 usw.), die Zahl 252 steht daneben. Die zweite Liste hat 61 Unterlisten mit zusammen 199 Paaren (Ereignis, Zeiger auf Eintrag), jedes Ereignis kleiner 252.
- Zusammen 918 Einträge mit 1.312 Gruppen; alle 729 verschiedenen Namen finden `sound/<name>.wav` (Groß/klein egal).
- Wort 2 ist immer 0, nur bei `frogs` -1. Wort 5 ist meist 100 (1.265-mal), sonst 0, 90, 130, 150, 155. Wort 3 liegt zwischen 5 und 300, Wort 4 bei 0 bis 12, dreimal -96 (`wterfall`), dreimal 100.
- Bild -2 bei 12 Gruppen (Dauergeräusche wie `apocamb`, `FUSE`, `GPHIAL`), Bild -5 bei 5 Gruppen ohne Namen (leere Zeichenkette), 4 davon direkt nach einer Gruppe mit Bild -2 (einmalig mit Python nachgesehen).
- Alle 444 Aufrufe von 189 und alle 1.069 Aufrufe von 162 mit festen Zahlen (von 1.197) treffen einen vorhandenen Satz und, mit Tonnummer ab 1 gezählt, einen vorhandenen Eintrag. Auch in Satz 0 (Nummern bis 231).

Vermutet: Tonnummer n ist Eintrag n - 1 (passt zu allen Aufrufen und zum Katalog von silver-sct, ist aber nicht gegen das Spiel geprüft); bei `-3` wird eine Gruppe zufällig gewählt; Wort 0 ist das Bild einer Animation, bei dem der Ton kommt; Wort 3 ist die Lautstärke (bis 255, zwei Werte darüber); `-7, -n` wiederholt die Gruppen, solange die Animation läuft; die zweite Liste ersetzt Bewegungsgeräusche aus Satz 0 für einzelne Figuren.

Offen: Wort 4 und Wort 5; Bild -2 und die Steuergruppen mit Bild -5 (Werte 50/10, 20/5, 300/100, 260/100, 80/100: vermutet Ein- oder Ausblenden); welche Figur welche Ersetzungsliste nimmt; was Modus und Ort von 162 genau bewirken.

## Musik (belegt, `audio_sound_table`)

Funktion 200 (`play_bgm`) nennt einen Namen, die Datei ist `sound/<name>.wav` (`music_file`). In allen Skripten 184 Aufrufe mit 27 Namen. 26 finden ihre Datei; `havenpt1` (in `h_torain`) nicht, gemeint ist vermutet `havnbpt1` (Schreibfehler im Original; was das Original dann spielt, ist offen).

Zehn der Namen enden auf 1 und haben einen zweiten Teil mit 2: `fugeapt1` (20 s, dann `fugeapt2` 59 s), `fugebpt1` (16/42), `gnbatpt1` (13/96), `gnocvp1` (43/102), `gudevlp1` (13/98), `havnbpt1` (15/258), `ievlbat1` (6/84), `interpt1` (21/64), `rainpt1` (48/278), `wpalpt1` (8/258). Die Skripte nennen nie den zweiten Teil. Der zweite Teil ist lang, der erste kurz. Unter den genannten Stücken und ihren zweiten Teilen tragen nur `rainpt2`, `wpalpt2`, `gudevlp2`, `sewerpt1` und `deadpt1` eine `smpl`-Schleife, kein erster Teil eines Paars. Daraus vermutet: das Spiel spielt den ersten Teil einmal und dann den zweiten in Schleife. `AudioDevice::play_music` macht es so (`music_loop_file`, `re::Mixer::play(intro, then, params)`), ohne Gegenprobe am Original.

Übrige Musik: `chains` 240 s, `metalon` 300 s, `verdante` 237 s, `gno` 88 s, `sewerpt1` 64 s, `deadpt1`/`deadin1` je 139 s, `dvdsadp1` 61 s, `icetomb` 35 s, `grandad` 27 s, `mushpt1` 13 s, `boatgon` 16 s, kurze Einwürfe `sting2`, `sting3`, `dsting`, `dfight` (4 bis 22 s). Ob Einwürfe in Schleife laufen oder danach die vorige Musik zurückkehrt, ist offen; `play_music` spielt jeden Namen in Schleife. Von keinem Skript genannt: `apocpt1`, `apocpt2`, `outropt1`, `outropt2`, `credits` (309 s). `credits` spielt die Exe im Abspann-Bildschirm einmal (belegt, `docs/module-ablauf.md`); die übrigen sind vermutet Sache der Exe.

## Sprache (belegt, `audio_sound_table`)

Der Name einer Antwort im Dialog (`levels/<gebiet>/<raum>/<raum>.eng`, `engine/assets/dialog`) ohne vorangestellte `?`, `+`, `$` ist die WAV im selben Raumordner (`speech_file("gno/entrance", "?PROOBV7")` = `levels/gno/entrance/proobv7.wav`): 2.031 der 2.483 Antworten haben so eine Datei. Ohne Sprache sind vor allem die Oberflächentexte in `levels/global/global.eng` (Tasten, Werte, Zauber) und Antworten wie `+DVDCHOO2`, `$BUZPOT2`, `GRADODG` (Kampfanleitung des Großvaters). Was `?`, `+`, `$` bedeuten, ist offen (vermutet: Frage mit Antwortauswahl, Auswahl der Gefährten, Handel).

Einmalig mit Python gezählt, nicht im Test: 168 WAV in Raumordnern gehören zu keiner Antwort der ENG desselben Ordners (z. B. `levels/gno/gnosnake/chrone.wav` bis `chrfour.wav`, die `global.eng` nennt; `levels/haven/h_camptp/dvdchoo.wav` zu `+DVDCHOO2`). Wie das Spiel sie findet, ist offen. Ob die Sprache in der deutschen Fassung deutsch ist, ist nicht angehört.

## Filmton (Nachtrag 02.12.2026)

`re/pcm_feed.h` (anvil): `re::PcmFeed`, eine Tonquelle, in die ein anderer Faden laufend PCM nachschiebt (Filmton aus `engine/video`). `re::Mixer::play` spielt sie wie einen Stream mit Umrechnung der Abtastrate; leer, aber offen heißt stumm stehen bleiben (Aussetzer gezählt), geschlossen und leer heißt Ende. Der Mischer meldet die gespielte Lage zurück (`frames_played`). Kategorie `SoundCategory::Film` (Kennung 3) mit eigener Lautstärke. `AudioDevice::latency_seconds()` nennt den Vorlauf des Ringpuffers (120 ms mit DirectSound, 0 still) für die Filmuhr. Benutzt von `engine/video/video_audio.h`, Belege in `docs/module-video.md` (Abschnitt "Filmton und Uhr", Test `video_audio_bridge`).

## Schnittstelle für andere Bausteine

```cpp
#include "audio/audio_device.h"
#include "audio/sound_table.h"

GameData data(dir);
AudioDevice audio(data);              // wirft nie wegen fehlender Soundkarte
const SoundTable sfx = load_sound_table(data);         // einmal beim Start, sound/sfxdefs.sct

// Raumskript: load_sound_set(s) braucht nichts zu laden; play_loaded_sound(n, mode, s, pos):
if (const SoundEntry* e = sfx.entry(s, n)) {
    const SoundVariant& v = e->variants[e->random ? rand() % e->variants.size() : 0];
    re::SoundParams p; p.loop = mode == -1; p.pan = /* aus pos und Kamera */ 0.0f;
    re::SoundHandle h = audio.play(sound_file(v.name), p);  // Rückgabe für stop_playing_sound (293), set_sound_volume (284)
}
audio.play_music("RAINPT1");                           // play_bgm (200): Vorspann, dann rainpt2 in Schleife
re::SoundParams speech; speech.category = SoundCategory::Speech;
audio.play(speech_file("gno/entrance", reply.name), speech);   // Dialogzeile
audio.set_category_volume(SoundCategory::Music, 0.7f);  // Optionen
audio.stop(h); audio.playing(h); audio.set_volume(h, 0.5f); audio.set_pan(h, -0.3f); audio.stop_all();
```

- `play` gibt 0 zurück, wenn die Datei fehlt oder unlesbar ist (einmal je Pfad ins Log). Kennungen werden nicht wiederverwendet, ein ausgespielter Ton meldet `playing() == false`.
- Ein `update()` im Spielfaden ist nicht nötig, alle Aufrufe sind fadensicher.
- Sind 48 Stimmen aktiv, verdrängt ein neuer Ton den ältesten Effekt ohne Schleife; Sprache und Musik werden nie verdrängt.
- `re::Mixer` lässt sich ohne Gerät benutzen (`render` in einen Puffer), `re::WaveDecoder` ohne Mischer.
- Bewegungsgeräusche der Figuren (Satz 0, Bildnummern, Ersetzungslisten) braucht die Figurenanimation: beim Bildwechsel die Gruppen des Eintrags mit passendem Bild spielen (vermutet, siehe oben).

## Integration

- `engine/CMakeLists.txt`: `anvil::win32` (Windows, bringt `dsound` mit) oder `anvil::sdl` für `re::AudioOutput`.
- `app/main.cpp`: nur `-sound <datei>` (einmal) und `-music <name>` (Schleife) eingehängt, Code in `app/audio_preview.h/.cpp`. Beispiel: `silver.exe -data <spiel> -music VERDANTE -sound sound/hoot.wav -quit 5`.
- `docs/xp-build.md` und `docs/formate.md` nicht angefasst. Beim Zusammenführen dort nachtragen: Meilenstein 6 (teilweise: Dekoder, Mischer, Ausgabe, Tontabelle, Musik, Sprachzuordnung; offen: Hörprobe, Anbindung an Skripte, Dialoge und Animation), Zeile `.wav` in der Bestandstabelle von `formate.md` (IMA-ADPCM, belegt, Verweis hierher), `engine/audio/` in der Tabelle "Aufbau", `-sound`/`-music` bei `app/`, Ton unter "Technik" (DirectSound 8, eigener Faden, 44100 Hz).

## Offene Punkte

- Hörprobe auf dem XP-Testrechner (Klang, Latenz, Lautstärkeverhältnisse); bisher nur Entwicklungsrechner ohne Anhören.
- Bedeutung der offenen Wörter in `sfxdefs.sct` (siehe oben), Ort und Modus von Funktion 162, Raumklang nach Lage (das Panorama ist vorbereitet).
- Ob Musik beim Raumwechsel weiterläuft, wenn derselbe Name kommt (viele Räume rufen `play_bgm` mit demselben Namen, teils in `if(call play_bgm(...))`; vermutet: Rückgabewert meldet, ob gewechselt wurde).
- Wie das Original die übrigen 168 Raum-WAV und die Antworten ohne Datei behandelt.
