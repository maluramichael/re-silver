#pragma once

namespace silver {

// Schaufenster (re-playbook Abschnitt 31): der Durchspiel-Lauf (engine/game/playthrough.h) sichtbar im Fenster. Die
// Routen aus tests/playthrough/ stecken als Ressourcen in der Exe (app/CMakeLists.txt). Oben rechts stehen Schritt und
// Zahl der Hilfen, am Ende "fertig, Hilfen: n", bis das Fenster geschlossen wird; Esc beendet. Eingaben ändern den
// Lauf nicht, silver.ini und die Spielstände des Spielers werden weder gelesen noch geschrieben, Filme entfallen.
//
//   silver.exe -data <dir> -showcase [-showcase-window x,y,b,h] [-showcase-speed n] [-showcase-sound] [-showcase-hold]
//   -showcase-window  Außenmaß in echten Pixeln; ohne: 640x480 in größtem passenden Faktor
//   -showcase-speed   1 = Echtzeit (30 Takte je Sekunde), jeder Takt wird gezeichnet
//   -showcase-sound   Ton an (sonst stumm; ab Tempo 2 ist der Spielton immer stumm, game/game_audio.h)
//   -showcase-hold    nach "fertig" offen bleiben (sonst schließt das Fenster nach 10 s; ein Abbruch bleibt immer)
//   -showcase-record datei.mp4  Video 1920x1080 im Breitbild mit Ton und Schritt, BT.709 (anvil re/video_recorder.h;
//                     ffmpeg im PATH)
//   -showcase-nomusic  ohne Hintergrundmusik (Effekte und Sprache bleiben), so für YouTube
//   -showcase-tempo x  Geschwindigkeit des Videos (Vorgabe 1): Logik und Takte bleiben, nur jeder x-te Takt wird ein
//   Bild -autopilot-seed n  Startwert des Zufalls (Vorgabe 1), um die Route gegen anderes Würfeln zu prüfen -mute -shot
//   datei.bmp [-shot-tick n]  -quit-tick n  -quit s    wie beim Spiel (Prüfen im Hintergrund)
bool showcase_requested();
int run_showcase();

}  // namespace silver
