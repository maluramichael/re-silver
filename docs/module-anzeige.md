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
| Hintergrundmodus | `app/main.cpp` | `-shot`, `-quit`, `-input` setzen `SILVER_BACKGROUND=1` |

## Regeln

- **Ganzzahlig** (`skalierung=ganzzahlig`, Vorgabe): Faktor `s = min(Breite/640, Höhe/480)`, gerundet auf die nächste ganze Zahl, solange das Bild höchstens 10 % über die Fläche ragt (`640·k ≤ 1,1·Breite` und `480·k ≤ 1,1·Höhe`), sonst abgerundet. Dieselbe Formel wie `make_ui_scale` in re-sacredgold. Beim Aufrunden fallen oben und unten bzw. links und rechts Ränder des Bildes weg (Lage negativ). Unter 1x wird eingepasst. Beispiele (Test `viewport_fit`): 1920x1080 → 2x, 1600x900 → 2x mit 30 Zeilen oben und unten beschnitten, 1366x768 → 1x (2x stünde 25 % über), 2560x1440 → 3x, 3840x2160 → 4x.
- **Einpassen** (`skalierung=einpassen`): größtes Rechteck mit 4:3, nicht ganzzahlig.
- **Ränder** (`raender=unscharf`, Vorgabe, oder `schwarz`): unscharf heißt, das Bild wird auf 32x24 gemittelt, auf 35 % abgedunkelt und linear über die ganze Fläche gestreckt (gerechnet in einem Viertel der Auflösung, dann per `StretchDIBits` vergrößert). Eigene Festlegung nach dem Vorbild re-sacredgold, dort zusätzlich mit Schatten am Bildrand.
- **Fenster** (`vollbild=nein`): Größe 640x480 mal `fenster_faktor`. `0` (Vorgabe) ist der größte Faktor, mit dem das Fenster samt Rahmen auf die Arbeitsfläche passt (`Window::fitting_scale`). Das Fenster lässt sich frei ziehen, das Bild folgt den Regeln oben.
- **Randlos** (`vollbild=ja`, `vollbild_exklusiv=nein`): Popup-Fenster in Monitorgröße.
- **Exklusiv** (`vollbild=ja`, `vollbild_exklusiv=ja`): Bildschirmmodus genau 640·k x 480·k, größtes k bis zur Desktopgröße, per `ChangeDisplaySettingsEx(CDS_FULLSCREEN)`. Wie das Original, das im Vollbild auf 640x480 umstellt, nur ganzzahlig größer. Kennt die Grafikkarte keinen solchen Modus, bleibt es randlos. Bei Alt-Tab stellt die Engine den Desktopmodus wieder her und minimiert sich, beim Zurückholen stellt sie wieder um.
- **Alt+Enter** wechselt zwischen Fenster und Vollbild (randlos oder exklusiv, je nach `vollbild_exklusiv`). Im Spielablauf (`-shell`) wird `vollbild=` sofort gespeichert. Alt+Enter geht nicht an `DefWindowProc` (sonst Menümodus und Warnton) und erscheint nicht als Eingabe-Taste im Spiel.
- **Maus einfangen**: `ClipCursor` auf den sichtbaren Teil des Bildes, nur solange das Spiel läuft (Zustand `Playing`; Menüs, Filme, Speichern und Laden lassen die Maus frei) und das Fenster vorne ist. Im Fenstermodus erst nach einem Klick ins Bild, damit Titelleiste und Rahmen greifbar bleiben; im Vollbild sofort. Frei bei Alt-Tab (`WM_ACTIVATE`), Fokusverlust, Minimieren, Verschieben oder Ziehen (`WM_ENTERSIZEMOVE`) und beim Schließen. Jedes Bild vergleicht die Engine die echte Begrenzung (`GetClipCursor`), weil Windows sie selbst aufhebt (Strg+Alt+Entf, UAC).
- **DPI**: `SetProcessDPIAware` über `GetProcAddress` (fehlt auf XP). Ohne streckt Windows ab Vista das Fenster bei mehr als 100 % als Bitmap, ganzzahlig wäre dann nicht ganzzahlig. Folge: Bei 150 % (Entwicklungsrechner) ist ein 640x480-Fenster wirklich 640x480 Pixel groß; deshalb ist `fenster_faktor=0` die Vorgabe.
- **Hintergrundmodus**: Läufe mit `-shot`, `-quit` oder `-input` (oder `SILVER_BACKGROUND=1`) öffnen das Fenster hinter allen anderen ohne Fokus, schalten nie ins Vollbild und fangen die Maus nie ein. Testläufe sollen niemandem den Bildschirm nehmen.

## Tests

- `viewport_fit`: Rechnung mit den Beispielen oben, Einpassen, leere Fläche.
- `viewport_present`: Ausgabe in einen Speicher-DC (DIB-Section 1600x900) ohne Fenster: Bild 2x mittig mit Kante bei x=160, Ränder schwarz bzw. dunkel getönt, Randbild aus `make_backdrop` links rot, rechts blau.
- `settings_*` in `test_savegame.cpp`: `silver.ini` mit den neuen Schlüsseln schreiben und lesen.

## Nicht geprüft

- Verhalten im echten Fenster auf dem Entwicklungsrechner (Alt+Enter, Wechsel des Bildschirmmodus, Einfangen bei Alt-Tab): Handtest durch der Autor steht aus.
- XP (Testrechner nicht verfügbar). `SetProcessDPIAware` fehlt dort, `ChangeDisplaySettingsEx` und `ClipCursor` gibt es.
