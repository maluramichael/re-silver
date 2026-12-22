# Ghidra-Projekt der Original-Exe

Die Analyse der Original-Exe liegt in einem eigenen, privaten Repo `re-silver-ghidra` neben diesem (`../re-silver-ghidra`). Hier im Engine-Repo liegt davon nichts: keine Ghidra-Projekte, kein Decompilat, keine Spieldateien.

## Benutzen (im Ghidra-Repo)

```
uv run tools/ghidra.py find maintain_equipped_ring      # Name oder 0xAdresse: Aufrufer, Disassembly, Decompilat
uv run tools/ghidra.py name 0x00401000 Bereich::name    # Fund zurückschreiben, committet und pusht
uv run tools/ghidra.py comment 0x00401000 "assumption: ..."
```

Der erste Lauf importiert `silver.exe` und analysiert sie (ein paar Minuten), braucht Ghidra 12.1.4.

## Stand der Einrichtung (22.12.2026)

| | |
|---|---|
| Programm | `silver.exe`, GOG 1.23 deutsch (Build 22789), SHA-256 `0fa0b60761dbb0ed7aa1c6e500f6b297c963e3dc0c256cff012d5f662ae3d507`, Basisadresse `0x400000` |
| Funktionen | 4304 gefunden, 664 von uns benannt |
| Herkunft der Namen | 110 aus den Fehlertexten der Exe (Originalnamen), 304 aus der Skriptfunktionstabelle, der Rest aus KI-, Modul- und Opcodetabellen und den Adressen in diesem Repo |
| Daten | 160 Beschriftungen, darunter die 102 globalen Spielvariablen |

Andere Spieldateien mit Spielcode gibt es nicht: `sdl2.dll` ist SDL2, `unins000.exe` der Deinstaller.

## Was dabei herauskam

- Die Skriptfunktionstabelle bei `0x6bd3c8` hat **309 Einträge (0 bis 308)**. silver-sct zählt 313; die Nummern 309 bis 312 sind in dieser Exe keine Zeiger. Die höchste in den Raumdateien benutzte Nummer ist 308 (`docs/module-script.md`).
- Bei allen 34 Funktionen, für die `docs/funktionen.tsv` eine Exe-Adresse nennt, steht dieselbe Adresse in der Tabelle.
- Die globalen Spielvariablen stehen als Zeigertabelle bei `0x6cad40`. Vier schon bekannte Adressen passen zur Nummer: `CLICKED_DOOR` `0x6d39e8` (31), `clicked_character` `0x6d39ec` (32), `open_all_doors` `0x7f6d30` (77), `saved_games_count` `0x7f084c` (81).
- Die Verhaltensmodule (`0x6b64b0`, 14 Zeilen) und KI-Arten (`0x6b6e50`, 20 Zeilen) sind je 176 Byte breit, das erste Wort ist die Funktion.
