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
| Funktionen | 4304 gefunden, 1130 von uns benannt (664 bei der Einrichtung, 457 aus dem Dekompilat mit SIL-5713, der Rest aus einzelnen Karten) |
| Herkunft der Namen | 110 aus den Fehlertexten der Exe (Originalnamen), 304 aus der Skriptfunktionstabelle, der Rest aus KI-, Modul- und Opcodetabellen und den Adressen in diesem Repo |
| Daten | 160 Beschriftungen, darunter die 102 globalen Spielvariablen |

Andere Spieldateien mit Spielcode gibt es nicht: `sdl2.dll` ist SDL2, `unins000.exe` der Deinstaller.

## Namen aus dem Dekompilat (SIL-5713)

Jeder dieser Namen hat eine zitierte Codestelle als Beleg, Vermutetes steht im Kommentar hinter `assumption:`. Verfahren und Skripte liegen im Ghidra-Repo unter `notes/naming/`. Gute Einstiege, wenn eine Karte wissen will, wie das Original etwas macht:

| Thema | Funktion |
|---|---|
| Aufgabenliste je Takt (Figur, Handler, Takt) | `Tasks::insert_message` `0x4e72a0`, `Tasks::set_current_handler` `0x4e6c70`, `Tasks::run_due_entries` `0x4e6eb0` |
| Trefferwurf im Nahkampf | `Combat::hit_chance_roll` `0x4966e0`, `Combat::resolve_parry` `0x4883c0` |
| Angriffsrunde (16 Plätze) | `Combat::attack_round_add` `0x4724f0`, `Combat::start_attack_or_walk` `0x482790` |
| Gegnergeneratoren | `Generators::create_enemy_generator` `0x4c7490`, `Generators::spawn_enemy_walk` `0x4c7090` |
| Wegsuche | `load_findpath_graph` `0x4b49d0`, `Path::init_search_state` `0x4b4200`, `Path::findpath_expand` `0x4b13a0` |
| Spielstand | `Save::read_game_file` `0x500a10`, `Save::restore_level_state` `0x501240` |
| Partikel | `Particles::create_system` `0x4ecad0`, `Particles::maintain_system` `0x4efcf0` |

Rund 480 Einträge ohne Aufrufer sind Sprungziele von `switch`, keine eigenen Funktionen: sie bekommen nur einen Kommentar.

## Was dabei herauskam

- Die Skriptfunktionstabelle bei `0x6bd3c8` hat **309 Einträge (0 bis 308)**. silver-sct zählt 313; die Nummern 309 bis 312 sind in dieser Exe keine Zeiger. Die höchste in den Raumdateien benutzte Nummer ist 308 (`docs/module-script.md`).
- Bei allen 34 Funktionen, für die `docs/funktionen.tsv` eine Exe-Adresse nennt, steht dieselbe Adresse in der Tabelle.
- Die globalen Spielvariablen stehen als Zeigertabelle bei `0x6cad40`. Vier schon bekannte Adressen passen zur Nummer: `CLICKED_DOOR` `0x6d39e8` (31), `clicked_character` `0x6d39ec` (32), `open_all_doors` `0x7f6d30` (77), `saved_games_count` `0x7f084c` (81).
- Die Verhaltensmodule (`0x6b64b0`, 14 Zeilen) und KI-Arten (`0x6b6e50`, 20 Zeilen) sind je 176 Byte breit, das erste Wort ist die Funktion.
