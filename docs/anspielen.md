# Frisch Gebautes anspielen und Hintergrundfenster

Karte #3749, Stand 16.12.2026, nach re-playbook Abschnitt 18 und 29.

## tools/try.py

Startet `silver.exe` an der Stelle, um die es geht, ohne Menü, mit echter Maus und Tastatur. Die Stellen stehen in `tools/try.txt` (`name|Beschreibung|Schalter von silver.exe`), ein neues Merkmal bekommt dort eine Zeile.

```
uv run --no-project python -I tools/try.py                  Liste, Nummer eingeben
uv run --no-project python -I tools/try.py keller           direkt starten (-game gno/boilarea)
uv run --no-project python -I tools/try.py keller --shot    unsichtbar, ein Bild unter .local/shots/try-keller.bmp, dann Ende
uv run --no-project python -I tools/try.py keller --shot --card 3749  das Bild zusätzlich nach ~/.claude/screenshots/re-silver/3749/
uv run --no-project python -I tools/try.py alle             alle Stellen gleichzeitig
uv run --no-project python -I tools/try.py zuschauen --count 4 --speed 8   Autopiloten mit Startwerten 1 bis 4 als Kacheln (-showcase)
```

Belegt am 16.12.2026: `keller -Shot` und `haus -Shot` (damals `tools/try.ps1`) enden mit Code 0 und liefern ein 640x480-Bild des Raums. `alle` und `zuschauen` sind nicht gelaufen (würden Fenster auf den Bildschirm legen).

## Hintergrundfenster über die Taskleiste holen

Im Hintergrundmodus (`SILVER_BACKGROUND=1`, gesetzt von `-shot`, `-quit`, `-input`, `-background`) liegt das Fenster außerhalb aller Bildschirme, ohne minimiert zu sein. Klickt man sein Taskleistensymbol, kommt es ohne Fokusklau mittig auf den Hauptbildschirm und zeigt das Bild (Anvil `re::win32::Window`, `engine/platform/window.cpp`). Schließen (X) schickt es wieder weg, der Lauf geht weiter. Von selbst kommt es nie hervor. Test `display_background_reveal` (tests/test_display.cpp): Klick (`SC_RESTORE`) holt es auf einen Bildschirm, der Vordergrund bleibt fremd, Schließen schickt es nach außen und beendet den Lauf nicht; ohne vorherigen Klick beendet Schließen den Lauf wie zuvor.

Nicht geprüft: echter Mausklick auf das Taskleistensymbol (der Test schickt die Nachricht, die Windows dafür sendet), Verhalten bei mehreren Monitoren.
