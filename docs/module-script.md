# Modul Skript: Raumskripte `.sct`

Stand 02.12.2026, geprüft an der GOG-Fassung 1.23 deutsch (Build 22789). Code: `engine/assets/script.h`, `engine/assets/script.cpp`, Test: `tests/test_script.cpp` (Filter `script`).

Ausführung der Skripte (Interpreter, Funktionstabelle, Spielvariablen): `docs/module-vm.md`.

"Belegt" heißt: der Leser liest alle 461 Dateien mit dieser Annahme fehlerfrei, und der Leser oder der Test prüft sie bei jedem Bau. "Vermutet" heißt: Deutung ohne Gegenprobe. "Offen" heißt: Rohdaten werden gelesen und aufbewahrt, die Bedeutung ist unbekannt.

## Quelle

Grundlage ist die Formatbeschreibung in silver-reversing-sct von nadavshemesh (Stand `b4a1a8d`, ohne Lizenz): `docs/sct/format.md`, `header.md`, `code.md`, `script.md`, `data.md`, `link.md` und die Kataloge in `docs/catalog/`. Gelesen wurden die Beschreibungen, zur Klärung einzelner Kodierungen auch die Musterliste im Quelltext (`sct/structure/pattern.c`), dazu die Übersetzungen in `out/*.tsct` als Gegenprobe. Nichts davon ist übernommen oder ausgeführt, der Leser ist eigenständig geschrieben. Eigene Befunde sind unten als solche markiert.

## Bestand

461 Dateien unter `silver/`: Raumskripte `levels/<gebiet>/<raum>/<raum>.sct`, Figurenskripte `chars/<name>/<name>.sct` (zum Beispiel `chars/albert/albert.sct`, setzt Werte wie Stufe, Stärke, Lebenspunkte) und `levels/map.sct` (Kartenorte). Zusammen 3.933 Skripte, 56.405 Anweisungen, 50.433 Verweise. 13 Dateien haben 1 Skript, 184 haben 2, 264 haben 3 oder mehr (Ausgabe des Tests).

## Aufbau der Datei

Alles little-endian in u32-Wörtern. Alle Angaben belegt (Leser prüft sie an jeder Datei):

| Lage | Inhalt | Herkunft |
|---|---|---|
| 0 | Prüfsumme: Summe aller Bytes ab Offset 4 (u32, Überlauf verworfen). `albert.sct`: 0x53da, im Test | eigener Befund; silver-sct: "unbekannt, vielleicht eine Kennung" |
| 4 | Kopf 8 x u32: Skriptzahl, Codeversatz, Versatz Skripttabelle, Datengröße in Byte, Datenversatz, Verweiszahl, Verweisversatz, Endversatz | silver-sct `header.md` |
| 4 + Codeversatz | Code: Skripte als Codeblöcke | silver-sct `code.md` |
| 4 + Tabellenversatz | Skripttabelle: je Skript u32 Wortversatz ab Codebeginn | silver-sct `script.md` |
| 4 + Datenversatz | Datenabschnitt | silver-sct `data.md` |
| 4 + Verweisversatz | Verweistabelle, je Eintrag u32 | silver-sct `link.md` |

Eigene Befunde zum Kopf:

- Alle Versätze zählen ab dem Kopfbeginn (Offset 4), der Codeversatz ist immer 0x20 (Kopfgröße ohne Prüfsumme).
- Die Abschnitte liegen lückenlos: Tabelle direkt hinter dem Code, Daten direkt hinter der Tabelle, Verweise direkt hinter den Daten, und der Endversatz plus 4 ist genau die Dateigröße.
- Ausnahme `chars/bigswamp/swampy.sct`: kein Prüfsummenwort, der Kopf beginnt bei Offset 0, der Endversatz ist die Dateigröße. Der Leser erkennt beide Formen am Endversatz. Warum gerade diese Datei abweicht, ist offen (vermutet: mit einem älteren Werkzeug geschrieben).

## Code

Der Code ist eine Folge von Codeblöcken; jedes Skript ist ein Block, dessen Beginn in der Skripttabelle steht. Die Kodierung stammt aus silver-sct `code.md`, wo nicht anders angegeben.

### Blöcke und Anweisungen

| Kodierung | Bedeutung | Stand |
|---|---|---|
| `fffffffc n` | Block, `n` Wörter einschließlich dieser zwei, dann Anweisungen bis genau zum Ende | belegt; dass `n` den Kopf mitzählt, ist eigener Befund |
| `1 0` Ausdruck Block | if | belegt |
| `1 1` Block | else | belegt |
| `1 2` | return | belegt |
| `1 7` Ausdruck Block | while (laut silver-sct mit begrenzter Durchlaufzahl) | belegt (Aufbau), Durchlaufgrenze vermutet |
| `1 8` | break | belegt |
| `1 9` ... | switch, siehe unten | belegt |
| `0 1 s` | Skript `s` dieser Datei ausführen | belegt |
| `0 3 f n` Ausdrücke | Spielfunktion `f` mit `n` Argumenten aufrufen | belegt |
| Ziel `7 op` [Ausdruck] | Zuweisung: `op` 0 `++`, 1 `--`, 2 `=`, 3 `+=`, 4 `-=`, 5 `\|=`, 6 `&=`; ab 2 folgt ein Ausdruck | belegt |

Ziel einer Zuweisung ist eine Datenvariable (`0 6`), ein Feldzugriff (`0 5`) oder eine Spielvariable (`0 2`, `0 4`); andere Ziele kommen nicht vor (belegt).

Switch (eigener Befund zum genauen Aufbau, silver-sct beschreibt Füllbytes und Versätze ohne feste Längen): `1 9 n sonst`, dann eine Wertetabelle mit genau 64 Einträgen, dann eine Sprungtabelle mit genau 64 Einträgen, dann der Ausdruck und der Block. Belegt: hinter dem `n`-ten Eintrag sind beide Tabellen immer 0, das größte `n` ist 63. Sprünge und `sonst` sind Byteversätze ab dem Wort `1` des Switch (`sonst` = `ffffffff`: kein Sonst-Fall) und treffen immer genau den Anfang einer Anweisung direkt im Switch-Block oder dessen Ende (belegt, der Leser rechnet sie in Anweisungsnummern um). Mehrere Fälle können denselben Sprung haben (`boilarea.sct` SCRIPT_17: Fälle 1 und 2).

### Ausdrücke

Ein Ausdruck ist `fffffffd n` und `n` Glieder. Ausgewertet wird laut silver-sct in Lesereihenfolge; ob es Vorrang gibt, ist offen.

| Glied | Bedeutung | Stand |
|---|---|---|
| `2 z` | Zahl `z` (s32) | belegt |
| `3 op` | 1 `+`, 2 `-`, 3 `*`, 4 `/`, 5 `%`, 6 `\|`, 7 `&` | belegt (Kodierung), Bedeutung nach silver-sct |
| `4 op` | 0 `<=`, 1 `>=`, 2 `==`, 3 `!=`, 4 `<`, 5 `>` | belegt (Kodierung), Bedeutung nach silver-sct |
| `6 op` Ausdruck | 0 `&&`, 1 `\|\|`; die rechte Seite folgt als eigener Ausdruck und zählt nicht zu `n` | eigener Befund, belegt; vermutet: damit das Original die rechte Seite überspringen kann |
| `0 ...` | Operand, siehe unten | belegt |

### Operanden

Ein Operand beginnt mit `0` und einem Artwort; Bit `0x20000000` im Artwort ist die Negation `!` (silver-sct). Belegt an Datenvariablen, Feldzugriffen, Aufrufen und beiden Arten Spielvariablen.

| Kodierung | Bedeutung | Stand |
|---|---|---|
| `0 6 d` | Wert der Datenvariable ab Datenwort `d` | belegt |
| `0 7 d` | Adresse des Datenworts `d` (Zeichenketten, Felder als Argumente) | belegt |
| `0 5 d` Ausdruck | Feldzugriff, Datenwort `d` plus Index | belegt (Aufbau), Schrittweite vermutet ein Wort |
| `0 3 f n` Ausdrücke | Aufruf mit Rückgabewert | belegt |
| `0 2 a b 4` | Spielvariable, globale Nummer `b`; `a` ist immer 0 | belegt (Aufbau, `a` = 0), Bedeutung nach silver-sct |
| `0 4 a b 4` | Spielvariable über Zeiger `a` und Versatz `b` | belegt (Aufbau), Bedeutung nach silver-sct |
| `0 8 f x` | Verweis auf Spielfunktion `f`; `x` ist bei beiden Vorkommen 2 | nur 2-mal in `levels/haven/havenadd/havenadd.sct` als Argument von Funktion 207; steht nur in silver-sct `pattern.c`, nicht in den Beschreibungen; `x` offen |

Das letzte Wort der Spielvariablen ist laut silver-sct die Bytezahl; in allen Dateien ist es 4 (belegt, der Leser prüft es). Die Namen der Spielvariablen und Funktionen stehen in silver-sct `docs/catalog/gamevars.md` und `functions.md` (94 von 313 Funktionen benannt, nach eigener Angabe teils geraten). Der Leser übernimmt keine Namen, er liefert die Nummern. In den Dateien kommen 281 verschiedene Funktionsnummern vor, die höchste ist 308.

## Daten und Verweise

Der Datenabschnitt hat keine Typangaben (silver-sct `data.md`). Er wird roh aufbewahrt (`ScriptFile::data`) und wortweise adressiert: Datenvariablen und Zeiger im Datenabschnitt nennen Wortnummern, nicht Bytes (belegt an `albert.sct`: Datenwort 0 enthält 25, ab Wort 25 steht `cough`). Zeichenketten sind nullterminiert und auf 4 Byte aufgefüllt; der Zeichensatz ist vermutet Windows-1252.

Verweistabelle (silver-sct `link.md`): oberes Byte ist die Art, die unteren 24 Bit sind eine Wortnummer.

- `0x40`: das Codewort trägt eine Datenwortnummer. Belegt und im Leser geprüft: die Menge dieser Verweise ist in jeder Datei genau die Menge der Wörter `d` in `0 5 d`, `0 6 d` und `0 7 d`, die der Codeleser findet. Das ist die stärkste Gegenprobe für den Codeleser, weil jede falsch gelesene Länge die Lage dieser Wörter verschieben würde.
- `0xc0`: das Datenwort trägt eine Datenwortnummer (Zeiger auf Zeichenketten und Felder). Belegt: alle zeigen in den Datenabschnitt.
- Andere Arten kommen nicht vor (belegt).

Wie lang eine Datenvariable ist und welchen Typ sie hat, steht nicht in der Datei. silver-sct schätzt Grenzen aus dem Abstand der Verweise; das ist eine Näherung und hier nicht nachgebaut (offen). Beispiel `levels/map.sct`: 29 Kartenorte zu je 9 Wörtern, beginnend mit Zeigern auf Gebiet, Raum und Namen (`haven`, `h_campbt`, `REB_CAMP`), abgeschlossen mit -1 (im Test).

## Besonderheiten der Originaldaten

- Verschachtelte Skripte: in `levels/lmetalon/black_in/black_in.sct` liegen 8 der 12 Skripte als Blöcke im Block von Skript 2 (dessen Länge reicht bis zum Codeende). Der Leser liest jedes Skript ab seinem Tabelleneintrag und vermerkt den umgebenden Block (`Script::parent`). Vermutet: Fehler beim Übersetzen der Originalquelle (fehlende schließende Klammer). Ob das Original die inneren Blöcke beim Verlassen des Raums mit ausführt, ist offen.
- Else ohne If davor: in `levels/spires/la_conec/la_conec.sct` und `levels/spires/steproom/steproom.sct` steht je einmal zwischen dem If-Block und dem Else noch ein Aufruf (silver-sct zeigt es genauso). Wie das Original ein solches Else auswertet, ist offen.
- Die Reihenfolge der Skripttabelle folgt nicht immer der Lage im Code (zum Beispiel `levels/atro/atro10/atro10.sct`: Skript 0 liegt hinten). Doppelte Einträge kommen nicht vor (belegt: der Leser würde sie als verschachtelt vermerken, der Test erlaubt das nur in `black_in.sct`).

## Gegenproben gegen silver-sct

- `levels/gno/boilarea/boilarea.sct` gegen `out/boilarea.tsct`: 20 Skripte, 20 Skriptaufrufe, 35 if, 1 else, 24 `++`, 1 Sonst-Fall, kein while, Aufbau von Skript 0 und Werte im ersten Aufruf von SCRIPT_16 (Funktion 24, laut Katalog `char_walk_to`, mit -758, -481, 1401), Zeichenketten `gno` und `boilintr` als Argumente aus dem Datenabschnitt. Einzige Abweichung: SCRIPT_17 hat in der Datei einen Switch mit 3 Fällen und 2 Aufrufen, die `.tsct` zeigt ihn leer. Darum 82 statt 80 Aufrufe, 27 statt 24 Fälle, 27 statt 25 break. Dieser Switch ist im Test einzeln geprüft.
- `chars/albert/albert.sct` gegen `out/albert.tsct`: 2 Skripte, 13 Spielvariablen, keine Aufrufe, Verweise und Zeichenketten.
- Skriptzahl aller Dateien gegen die Zahl der Skriptmarken in allen `out/*.tsct` (einmalige Prüfung mit Python, nicht im Test): bei 455 Dateien gleich; die 2 Abweichungen (`entrance`, `moss`) kommen daher, dass `out/` nur einen Namen je Datei kennt, beide Namen gibt es zweimal.
- Aufrufzahlen je Funktion über alle Dateien liegen knapp über den Referenzzahlen im Katalog (Funktion 151: 672 statt 664, 24: 247 statt 243, 160: 325 statt 323). Vermutet: `out/` hat 459 statt 461 Dateien und lässt Inhalte wie den Switch in SCRIPT_17 aus.

## Belegt, vermutet, offen

Belegt (Leser oder Test, alle 461 Dateien): Kopf, Prüfsumme, lückenlose Abschnitte, Block-, Anweisungs-, Ausdrucks- und Operandenkodierung wie oben, Switch-Tabellen mit 64 Einträgen und Sprüngen auf Anweisungsanfänge, logische Operatoren mit eigenem Ausdruck, Verweistabelle passt genau zum gelesenen Code, Datenzeiger zeigen in die Daten.

Vermutet (nach silver-sct, nicht selbst geprüft): Skript 0 läuft beim Laden des Raums, Skript 1 in jedem Takt, Skript 2 beim Verlassen; Auswertung der Ausdrücke von links nach rechts; while mit Durchlaufgrenze; Bedeutung der Spielvariablen und Funktionsnummern laut Katalog; Zeichensatz Windows-1252.

Offen: Vorrang der Operatoren; Typen und Grenzen der Datenvariablen; zweiter Wert des Funktionsverweises `0 8`; Verhalten bei Else ohne If und bei den verschachtelten Skripten in `black_in.sct`; warum `swampy.sct` kein Prüfsummenwort hat; Bedeutung der meisten Funktionen (die Engine muss sie nachbauen, das ist Arbeit für die Integration).
