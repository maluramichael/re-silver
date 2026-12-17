# Anzeige: Fenster, Vollbild, Skalierung, Ränder, Maus (Stand 5.12.2026)

Anlass: Karte #3318. Alle Spiele-Nachbauten sollen sich bei Anzeige und Steuerung gleich verhalten. Vorbild für Regeln und Namen ist re-sacredgold (`engine/gfx/viewport.cpp`, `engine/platform/window.cpp`, `app/display.cpp`, `docs/module-ui.md`); re-silver bleibt bei GDI, weil das Spielbild ohnehin ein 640x480-Surface aus dem Software-Renderer ist.

## Vorher

`Window::present` streckte das Bild per `StretchDIBits` auf die ganze Client-Fläche: Seitenverhältnis verloren, keine Ränder, kein Vollbild, kein Alt+Enter. `vollbild=` und `aufloesung=` in `silver.ini` waren nur vorbereitet. Die Maus wurde nur während eines Linksklicks per `SetCapture` gehalten, jede Ansicht rechnete die Mausposition selbst um.

## Aufbau

| Teil | Datei | Aufgabe |
|---|---|---|
| Rechnung | `engine/gfx/viewport.h/.cpp` | `fit_view` (Lage und Größe des Bildes), `make_backdrop` (unscharfes Randbild), ohne Fenster, getestet |
| Ausgabe | `engine/platform/window.cpp` `present_surface` | Bild mittig, Ränder schwarz oder unscharf, ohne Flackern (Bildrechteck per `ExcludeClipRect` ausgespart) |
| Fenster | `engine/platform/window.h/.cpp` `Window` | Modi, Alt+Enter, DPI, Maus-Umrechnung `mouse_in`, Einfangen `set_mouse_confined`, Hintergrundmodus |
| Spiel | `app/game_shell.cpp` | Werte aus `silver.ini`, speichert nach Alt+Enter, fängt die Maus nur im Zustand `Playing` |
| Hintergrundmodus | `app/main.cpp` | `-shot`, `-quit`, `-quit-tick`, `-headless`, `-input` setzen `SILVER_BACKGROUND=1` |

## Regeln

- **Ganzzahlig** (`skalierung=ganzzahlig`, Vorgabe): Faktor `s = min(Breite/640, Höhe/480)`, gerundet auf die nächste ganze Zahl, solange das Bild höchstens 10 % über die Fläche ragt (`640·k ≤ 1,1·Breite` und `480·k ≤ 1,1·Höhe`), sonst abgerundet. Dieselbe Formel wie `make_ui_scale` in re-sacredgold. Beim Aufrunden fallen oben und unten bzw. links und rechts Ränder des Bildes weg (Lage negativ). Würde das Abrunden das Bild um mehr als ein Viertel verkleinern (`k < 0,75·s`), wird gebrochen eingepasst (25-%-Grenze aus re-playbook Abschnitt 5, bei gruntz war Faktor 1 statt 1,78 zu klein); praktisch gilt ganzzahlig damit ab Faktor 2. Unter 1x wird eingepasst. Beispiele (Test `viewport_fit`): 1920x1080 → 2x, 1600x900 → 2x mit 30 Zeilen oben und unten beschnitten, 1366x768 → eingepasst 1024x768 (2x stünde 25 % über, 1x wäre 37 % kleiner), 1920x1200 → 2x (2,5 abgerundet, nur 20 % kleiner), 2560x1440 → 3x, 3840x2160 → 4x.
- **Einpassen** (`skalierung=einpassen`): größtes Rechteck mit 4:3, nicht ganzzahlig.
- **Ränder** (`raender=unscharf`, Vorgabe, oder `schwarz`): unscharf heißt, das Bild wird auf 32x24 gemittelt, auf 35 % abgedunkelt und linear über die ganze Fläche gestreckt (gerechnet in einem Viertel der Auflösung, dann per `StretchDIBits` vergrößert). Eigene Festlegung nach dem Vorbild re-sacredgold, dort zusätzlich mit Schatten am Bildrand.
- **Breitbild** (`seitenverhaeltnis=16:9` oder `16:10`, Launcher Reiter Grafik, nie im Original-Modus): Die Spielansicht ist 480 Zeilen hoch und so breit, wie der Hintergrund des Raums reicht, höchstens 854 bzw. 768 (`play_view_width`, `GameView::play_width`). Räume mit 640 Breite bleiben 4:3 mit Rand. Der breitere Ausschnitt gilt nur zum Zeichnen und für die Maus, die Takte laufen mit dem Sichtfenster 640x480 des Originals. Oberfläche und Dialoge stehen mittig (`InputFrame::ui_dx`), Menüs, Inventar, Handel und Weltkarte bleiben 640x480. Belegt durch einen Lauf in `haven/h_camptp` (17.12.2026): derselbe Klick gibt in 4:3 und 16:9 denselben Laufbefehl. Test `wide_camera_play`. Offen: Oberfläche an den Bildrändern, freie Auflösung (`aufloesung=` wirkt nicht), 4K und Direct3D 9.
- **Scharfe Szene** (`scharf=aus|auto|2|3|4`, Launcher Reiter Grafik "Sharp figures", `-sharp n|auto`; `auto` nimmt die Fensterhöhe geteilt durch 480, gerundet, 1 bis 4, und folgt Alt+Enter und Fenstergröße, nie im Original-Modus; Karte #3299, Meilenstein 9, Stufe 2): Im laufenden Spiel (nicht im Menü) ist das Bild `n` mal so breit und hoch wie die Spielansicht. `GameView::draw_sharp` zeichnet die Ansicht wie sonst auf ein Bild in Spielgröße (mit einer Kopie ohne Effekte und Oberfläche) und die Szene zusätzlich mit `RoomScene::draw(..., zoom = n)`: Hintergrund ganzzahlig vergrößert, Figuren, Schatten und Ringe in voller Auflösung gerastert. Was sich vom reinen Szenenbild unterscheidet (Effekte, Oberfläche, Zeiger), kommt ohne Filter vergrößert darüber (`merge_changed`, derselbe Weg wie im Schaufenster, `draw_hd`). Das Vorschaubild für Spielstände wird beim Öffnen des Spielmenüs eigens in Spielgröße gezeichnet (`capture_preview`), nicht auf das große Bild: in 0.11.0 landete dort nur ein 640x480-Ausschnitt oben links in einem schwarzen Bild (belegt an `vorschau-fehler-0.11.0.png`, behoben in 0.11.1). Die Logik und die Maus merken nichts davon (die Maus rechnet auf `output_w` x `output_h` um, nicht auf die Bildgröße). Belegt durch Bildvergleich in `haven/h_camptp` bei 1 und 3 (17.12.2026, Bild `scharf-vergleich-1x-3x.png`). Test `wide_camera_play` (Einstellung). Vermutet: Das Zeichnen der Szene doppelt (klein für den Vergleich, groß) kostet auf alter Hardware spürbar; Faktor 2 ist der Einstieg. Der Zeiger und die Oberfläche bleiben grob (Stufe 3).
- **Fenster** (`vollbild=nein`): Größe 640x480 (im Breitbild 854 bzw. 768 breit) mal `fenster_faktor`. `0` (Vorgabe) ist der größte Faktor, mit dem das Fenster samt Rahmen auf die Arbeitsfläche passt (`Window::fitting_scale`). Das Fenster lässt sich frei ziehen, das Bild folgt den Regeln oben.
- **Randlos** (`vollbild=ja`, `vollbild_exklusiv=nein`): Popup-Fenster in Monitorgröße.
- **Exklusiv** (`vollbild=ja`, `vollbild_exklusiv=ja`): Bildschirmmodus genau 640·k x 480·k, größtes k bis zur Desktopgröße, per `ChangeDisplaySettingsEx(CDS_FULLSCREEN)`. Wie das Original, das im Vollbild auf 640x480 umstellt, nur ganzzahlig größer. Kennt die Grafikkarte keinen solchen Modus, bleibt es randlos. Bei Alt-Tab stellt die Engine den Desktopmodus wieder her und minimiert sich, beim Zurückholen stellt sie wieder um.
- **Alt+Enter** wechselt zwischen Fenster und Vollbild (randlos oder exklusiv, je nach `vollbild_exklusiv`). Im Spielablauf (`-shell`) wird `vollbild=` sofort gespeichert. Alt+Enter geht nicht an `DefWindowProc` (sonst Menümodus und Warnton) und erscheint nicht als Eingabe-Taste im Spiel.
- **Maus einfangen**: `ClipCursor` auf den sichtbaren Teil des Bildes, nur solange das Spiel läuft (Zustand `Playing`; Menüs, Filme, Speichern und Laden lassen die Maus frei) und das Fenster vorne ist. Im Fenstermodus erst nach einem Klick ins Bild, damit Titelleiste und Rahmen greifbar bleiben; im Vollbild sofort. Frei bei Alt-Tab (`WM_ACTIVATE`), Fokusverlust, Minimieren, Verschieben oder Ziehen (`WM_ENTERSIZEMOVE`) und beim Schließen. Jedes Bild vergleicht die Engine die echte Begrenzung (`GetClipCursor`), weil Windows sie selbst aufhebt (Strg+Alt+Entf, UAC).
- **Ein Zeiger**: Der Spielablauf zeichnet seinen Zeiger selbst (`ui::MouseCursor`, im Spiel `GameView::draw`). Darum blendet `Window::set_cursor_hidden` den Windows-Zeiger über der Client-Fläche aus (`WM_SETCURSOR` mit `HTCLIENT`, `SetCursor(nullptr)`). Über Titelleiste und Rahmen bleibt er sichtbar. Vorher waren zwei Zeiger zu sehen (5.12.2026).
- **DPI**: `SetProcessDPIAware` über `GetProcAddress` (fehlt auf XP). Ohne streckt Windows ab Vista das Fenster bei mehr als 100 % als Bitmap, ganzzahlig wäre dann nicht ganzzahlig. Folge: Bei 150 % (Entwicklungsrechner) ist ein 640x480-Fenster wirklich 640x480 Pixel groß; deshalb ist `fenster_faktor=0` die Vorgabe.
- **Hintergrundmodus** (re-playbook Abschnitt 18): Läufe mit `-shot`, `-quit`, `-quit-tick`, `-headless` oder `-input` (oder `SILVER_BACKGROUND=1`, gesetzt auch von `tools/build.ps1` für `silver_test`) öffnen das Fenster minimiert ohne Fokus (`SW_SHOWMINNOACTIVE`), schalten nie ins Vollbild, fangen die Maus nie ein, bleiben still (`AudioDevice` öffnet kein DirectSound, der Mischer läuft wie ohne Tonausgabe weiter) und lesen oder schreiben `silver.ini` neben der Exe nicht (nur ein ausdrückliches `-ini`). `-shot` liest das Surface, nicht den Bildschirm, darum stört das minimierte Fenster nicht. Testläufe sollen niemandem den Bildschirm, die Maus oder den Ton nehmen.

## Tests

Alle laufen unsichtbar und ohne Spieldaten (re-playbook Abschnitt 22, Karte #3358). Im Hintergrundmodus spielt `Window` Fenstermodi, exklusives Vollbild und Mausfang nur durch und merkt sich das Ergebnis (`planned_rect`, `planned_style`, `exclusive_width`, `clip_rect`): kein Popup, kein Moduswechsel (nur `ChangeDisplaySettingsEx` mit `CDS_TEST`), kein `ClipCursor`. "Vorne" heißt dort: per `WM_ACTIVATE` aktiviert. Die Tests schicken Alt+Enter, Aktivieren, Klicks und Fokusverlust per `SendMessage` an das minimierte Testfenster.

- `viewport_fit`: Lage und Größe mit den Beispielen oben, Einpassen, leere Fläche.
- `viewport_present`: Ausgabe in einen Speicher-DC (DIB-Section 1600x900) ohne Fenster: Bild 2x mittig mit Kante bei x=160, Ränder schwarz bzw. dunkel getönt, Randbild aus `make_backdrop` links rot, rechts blau.
- `display_scale_table`: die Faktortabelle aus Abschnitt 22 für 640x480 und 1024x768 (10-%-Regel, 25-%-Grenze).
- `display_mouse_roundtrip`: `WM_MOUSEMOVE` im randlosen Fenster landet über `mouse_in` auf demselben Bildpixel, außerhalb geklemmt.
- `display_window_modes`: randlos `WS_POPUP` in Monitorgröße, zurück ins Fenster mit 640x480, exklusiv wählt 640·k x 480·k oder keinen Modus, Bildschirmmodus danach unverändert.
- `display_alt_enter`: einmal umschalten, gehalten nicht nochmal, Enter keine Taste, `WM_SYSCHAR` verschluckt, Enter allein bleibt Taste, mit `vollbild_exklusiv` exklusiv.
- `display_mouse_capture`: erst nach Klick (links oder rechts), frei bei `WA_INACTIVE`, `WM_KILLFOCUS`, `WM_ENTERSIZEMOVE`, Minimieren und im Menü; Rechteck = Bild innerhalb des Fensters; randlos sofort mit dem sichtbaren Bild; die echte Begrenzung ist nie unser Rechteck.
- `display_borders`: gebrochener Faktor 1,5 (1280x720), Bild genau von x = 160 bis 1119, Ränder schwarz bzw. rot getönt und dunkler.
- `display_input`: Tasten und Maustasten, Fokusverlust löscht alle (auch Alt).
- `display_background_never_foreground`: Fenster minimiert, der Vordergrund gehört nie dem Testprozess.
- `settings_*` in `test_savegame.cpp`: `silver.ini` mit den neuen Schlüsseln schreiben und lesen.
- Lauf aus der Shell (5.12.2026): `silver.exe -shell -input ...` bis in den Spielzustand, in 113 Proben nie im Vordergrund, Mausbegrenzung unverändert, Log "Ton aus (läuft still weiter): Hintergrundmodus", keine `silver.ini` angelegt.

## Nicht geprüft

- Der echte Wechsel des Bildschirmmodus (exklusiv) am Monitor: im Test nur mit `CDS_TEST`. Von Hand bestätigt am 5.12.2026: Fenster, Menü, Alt-Tab und Alt+Enter randlos, nicht exklusiv.
- XP (Testrechner nicht verfügbar). `SetProcessDPIAware` fehlt dort, `ChangeDisplaySettingsEx` und `ClipCursor` gibt es.
- Weggelassen aus der Vorlage, weil re-silver es nicht hat: Mausrad, Kamera-Drehung, D3D9-Geräteverlust.
