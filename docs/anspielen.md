# Frisch Gebautes anspielen und Hintergrundfenster

Karte #3749, Stand 16.12.2026, nach re-playbook Abschnitt 18 und 29.

## tools/try.ps1

Startet `silver.exe` an der Stelle, um die es geht, ohne Menü, mit echter Maus und Tastatur. Die Stellen stehen in `tools/try.txt` (`name|Beschreibung|Schalter von silver.exe`), ein neues Merkmal bekommt dort eine Zeile.

```
pwsh -File tools/try.ps1                  Liste, Nummer eingeben
pwsh -File tools/try.ps1 keller           direkt starten (-game gno/boilarea)
pwsh -File tools/try.ps1 keller -Shot     unsichtbar, ein Bild unter .local/shots/try-keller.bmp, dann Ende
pwsh -File tools/try.ps1 keller -Shot -Card 3749   das Bild zusätzlich nach ~/.claude/screenshots/re-silver/3749/
pwsh -File tools/try.ps1 alle             alle Stellen gleichzeitig
pwsh -File tools/try.ps1 zuschauen -Count 4 -Speed 8   Autopiloten mit Startwerten 1 bis 4 als Kacheln (-showcase)
```

Belegt am 16.12.2026: `keller -Shot` und `haus -Shot` enden mit Code 0 und liefern ein 640x480-Bild des Raums. `alle` und `zuschauen` sind nicht gelaufen (würden Fenster auf den Bildschirm legen).

## Hintergrundfenster über die Taskleiste holen

Im Hintergrundmodus (`SILVER_BACKGROUND=1`, gesetzt von `-shot`, `-quit`, `-input`, `-background`) liegt das Fenster minimiert außerhalb aller Bildschirme. Klickt man sein Taskleistensymbol, kommt es ohne Fokusklau mittig auf den Hauptbildschirm und zeigt das Bild (`Window::reveal`, `engine/platform/window.cpp`). Schließen (X) schickt es wieder weg, der Lauf geht weiter. Von selbst kommt es nie hervor. Test `display_background_reveal` (tests/test_display.cpp): Klick (`SC_RESTORE`) holt es auf einen Bildschirm, der Vordergrund bleibt fremd, Schließen minimiert und schiebt es nach außen und beendet den Lauf nicht; ohne vorherigen Klick beendet Schließen den Lauf wie zuvor.

Nicht geprüft: echter Mausklick auf das Taskleistensymbol (der Test schickt die Nachricht, die Windows dafür sendet), Verhalten bei mehreren Monitoren.
