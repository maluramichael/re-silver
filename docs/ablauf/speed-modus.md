# Ablauf: Eingabefolge, Zeitquelle, Speed-Modus

Ausgelagert aus `docs/module-ablauf.md`.

## Eingabefolge (`engine/game/input_script.h`)

`-input "folge"` oder `-input @datei`. Befehle sind durch `;` oder Zeilenende getrennt, Werte durch `,`; Zeilen, die mit `#` beginnen, sind Kommentare. Koordinaten in 640 x 480. Zeitbasis sind Logiktakte zu 1/30 s ab Programmstart; der Zähler läuft auch, während die Spiellogik steht (Menü, Film, Weltkarte). In Klammern die Dauer, der folgende Befehl wirkt erst danach.

| Befehl | Takte | Wirkung |
|---|---|---|
| `wait,s` / `ticks,n` | s x 30 / n | warten |
| `click,x,y`, `rclick,x,y`, `ctrlclick,x,y` | 2 | drücken, im nächsten Takt loslassen |
| `dclick,x,y` | 4 | zwei Klicks im Abstand von 2 Takten |
| `move,x,y`, `down,x,y`, `drag,x,y`, `up`, `rdown,x,y`, `rup` | 1 | Maus, Kampfgesten |
| `key,<taste>`, `type,text` | 1 | Taste (`esc return space tab quote back del up down pgup pgdn f1..f12` oder Zeichen), Text tippen |
| `hold,<taste>`, `release,<taste>`, `ctrl,1\|0`, `shift,1\|0` | 0 | Tasten halten, wirkt mit dem nächsten Befehl |
| `goto,gebiet/raum[,zustand]`, `var,wort,wert`, `map`, `orb,kugel[,stufe]`, `exit,n\|gebiet[/raum]`, `walk,x,y,z`, `clickzone,art` | 1 | Werkzeuge (`docs/module-handlung.md`) |
| `shot,datei.bmp`, `snapshot,datei.sav` | 1 | Bild, Schnappschuss |
| `die`, `end`, `chronicler` | 1 | Gruppe besiegt, Spielende, Speichern beim Chronisten |
| `quit` | 1 | Ende |

Der Spielablauf zählte bis 06.12.2026 in Bildern zu 1/20 s. `wait,s` bleibt in Sekunden, ergibt dort jetzt aber 30 statt 20 Logiktakte; ältere Befehlszeilen im Spielablauf mit langen Wartezeiten treffen also andere Spielstellen (`docs/module-kampf.md`, Bildbelege).

Auch ältere `-game -input`-Zeilen verschieben sich: `shot` dauert jetzt 1 Takt (vorher 0), `click`, `rclick` und `ctrlclick` 2 (vorher 1, ohne eigenes Loslassen), `dclick` 4 (vorher 3), `var` und `map` 1 (vorher 0). Beim Umbau fiel das an einer Probe auf: `shot,a.bmp;rclick,320,240` nahm vorher das schon offene Kreismenü auf, jetzt den Raum davor; bei gleichen Takten waren die Bilder alt und neu bytegleich. Die Aufrufe bei den Bildbelegen in `module-kampf.md`, `module-magie.md` und `module-gegenstaende.md` sind auf dem Stand von damals und treffen heute leicht andere Takte.

## Zeitquelle (`re/timeline.h`, Karte 3469)

Die Schleife zählt Logiktakte in `re::Timeline` (30 Hz, höchstens 10 Takte nachholen). Die Uhr bestimmt nur, wie viele Takte fällig sind. Aus dem Zähler leiten sich ab: `InputFrame::ui.time` (HUD- und Kreismenü-Animationen, Doppelklick, Haltezeiten der Kampfgesten), die Filmzeit, die Eingabefolge, `-shot-tick`, `-quit-tick`. Raumanimationen, Dialogzeilen, Magie und Figuren rechneten schon vorher in Takten der Session. Auch der animierte Mauszeiger (`ui::MouseCursor`) nimmt sein Bild allein aus dieser Zeit; bis 07.12.2026 zählte er ab dem Bild, in dem er zuerst gezeichnet wurde, also je nach Tempo verschieden (Test `timeline_mouse_cursor`; zu sehen war es nicht, die Bilder der Animation sind 1x1).

Befund am Code vor dem Umbau (06.12.2026): Filme liefen nach der Uhr (`-game` auch mit `-input`), HUD-Animationen im freien Spiel nach der Uhr, Sprache und Geräusche spielten im Menü weiter, während die Logik stand, und das Raumarchiv der Darstellung hing davon ab, wie oft gezeichnet wurde.

- **Sprünge** laufen über eine Stelle (`Timeline::jump`): neues Spiel, Laden, Raumwechsel (auch durch `goto`), Ende oder Überspringen eines Films. Angesammelte Zeit verfällt.
- **Ton** (`game/game_audio.h`): er wird von der Logik angestoßen und hat keine eigene Uhr. Steht die Logik (Spielmenü, Weltkarte), halten Effekte und Sprache an (`Mixer::set_hold`), die Musik läuft weiter (eigene Wahl). Ab `-speed 2` ist er stumm.
- **Darstellung:** `GameView::update` bringt Raumarchiv und Raumanimationen nach jedem Takt auf Stand, auch wenn nicht gezeichnet wird.
- **Filme** enden nach Bildzahl durch Bildrate (`VideoView::duration`), dekodiert wird erst beim Zeichnen. Der Filmton läuft seit dem 22.12.2026 auch im Spielablauf über das Tongerät des Spiels (`app/game_shell.cpp`, Test `video_game_flow_sound`); vorher rief nur der Betrachter `-video` `start_audio`, Filme im Spiel waren stumm (Karte 5575).

Belegt ohne Tongerät mit einem Doppel, das je Stimme die Position meldet (`tests/test_timeline.cpp`): Sprache an der Stelle der Zeile, im Menü angehalten, nach dem Überspringen die neue Zeile; nach Laden und Raumwechsel nur Musik und Schleifen des Raums von vorn; im Zeitraffer keine Stimme und danach nichts aufgestaut.

## Speed-Modus (re-playbook Abschnitt 29)

| Schalter | Wirkung |
|---|---|
| `-speed n` | n Logikschritte je Bild, Eingaben und Aufnahmen in der inneren Schleife |
| `-headless` | kein Warten, kein Ton, gezeichnet nur an Aufnahme-Takten; braucht ein Ende (`-quit-tick`, `-quit` oder `quit`) |
| `-shot-tick n` (mit `-shot datei.bmp`), `-quit-tick n` | Bild und Ende nach Logiktakt n (wie `ticks,n;shot` in der Eingabefolge) |
| `-game gebiet/raum -state n` | Sprung |
| `-load datei.sav` | direkt in einen Spielstand oder Schnappschuss |
| `-snapshot datei.sav [-snapshot-tick n]` | Stand nach Takt n, ohne `-snapshot-tick` am Ende |
| `-snapshot-dir ordner` | ein Stand je Raumwechsel (`<nummer>-<gebiet>_<raum>.sav`) |
| `-autopilot` | Filme, Dialoge, Fragen (Ja), Gefährtenwahl (alle), Händler und Weltkarte durchklicken; keine Rätsel, kein Laufen |

Am Ende steht `x s Spielzeit in y s (n Takte)` im Log. Sobald eine Eingabefolge, `-speed`, `-headless`, `-shot-tick`, `-quit-tick` oder `-snapshot-tick` gesetzt ist, läuft die Schleife in festen Schritten (ein Logiktakt je Schritt). Ein normaler Start läuft nicht in festen Schritten: die Uhr bestimmt die Zahl der Takte (geändert hat sich dort nur, was unter Zeitquelle steht).

**Schnappschüsse** sind gewöhnliche Spielstände (Format: `docs/module-ablauf.md`, Spielstände), ohne Vorschaubild. Geschrieben wird nur, wo das Spiel speichern kann: mitten in einem Dialog, Film oder Auftritt wartet die Anforderung auf den ersten möglichen Takt. Nicht im Stand und darum nach dem Laden neu: der Taktzähler des Laufs (Eingabefolge und `-shot-tick` zählen ab 0), offene Fenster, Mausposition (für denselben Bildvergleich nach dem Laden `move,x,y` mitgeben), Gestenzustand und Zähler der Autopiloten.

**Bytegleich:** `uv run --no-project python -I tools/probe_speed.py` lässt drei Fälle (Raum mit Magie und Gegner, neues Spiel mit Autopiloten, Spielablauf mit Film und Menü) normal, mit `-speed 8` und mit `-headless` laufen und vergleicht die Bilder. Gemessen am 06.12.2026 auf dem Entwicklungsrechner: 120 s Spielzeit (neues Spiel) normal in 120 s, mit `-speed 8` in 15 s, kopflos in 3 s.

Offen: ein Lauf durch die ganze Handlung bis zum Abspann (Karte 3297, der Autopilot ist die Grundlage); Aufnahme eigener Eingaben als Eingabedatei.
