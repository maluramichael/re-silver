#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace silver {

// Raumskripte .sct (levels/<gebiet>/<raum>/<raum>.sct, chars/<name>/<name>.sct, levels/map.sct, 461 Dateien).
// Formatwissen aus silver-reversing-sct von nadavshemesh, docs/sct/*.md (nur gelesen, ohne Lizenz, kein Code
// übernommen). Eigene Befunde und Prüfungen: docs/module-script.md, tests/test_script.cpp.
//
// Datei (little-endian, alles in u32-Wörtern):
//   u32 Prüfsumme       Bytesumme der Datei ab Offset 4 (eigener Befund, belegt an 460 Dateien; fehlt nur bei
//                       chars/bigswamp/swampy.sct, dort beginnt die Datei direkt mit dem Kopf)
//   Kopf 8 x u32        Skriptzahl, Codeversatz (immer 0x20), Versatz Skripttabelle, Datengröße, Datenversatz,
//                       Verweiszahl, Verweisversatz, Endversatz; alle Versätze ab Kopfbeginn (Offset 4)
//   Code                Skripte als Codeblöcke, Adressen in Wörtern ab Codebeginn
//   Skripttabelle       je Skript u32 Wortversatz seines Blocks im Code
//   Daten               untypisierte Wörter (Zahlen, Felder, Zeichenketten, Datenindizes)
//   Verweistabelle      je u32: oberes Byte 0x40 (Codewort trägt Datenindex) oder 0xc0 (Datenwort trägt
//                       Datenindex), untere 24 Bit Wortversatz. Belegt: die 0x40-Verweise treffen genau die
//                       Datenindizes, die der Codeleser findet (alle Dateien, im Leser geprüft).
// Die Abschnitte liegen lückenlos hintereinander, der Endversatz trifft das Dateiende (belegt, im Leser geprüft).

// Wert in einem Ausdruck oder Ziel einer Zuweisung. Kodierung: u32 0, u32 Art (Bit 0x20000000 = Negation "!"),
// dann je Art weitere Wörter.
enum class ScriptOperandKind : uint32_t {
    GameVar = 2,  // 0 2|4 a b Größe: Spielvariable (Art 2: globale Nummer b, Art 4: Zeiger a + Versatz b)
    Call = 3,     // 0 3 Funktion Argumentzahl, dann so viele Ausdrücke: Aufruf einer Spielfunktion
    Index = 5,    // 0 5 Datenwort, dann ein Ausdruck: Feldzugriff daten[wort + index]
    Var = 6,      // 0 6 Datenwort: Wert im Datenabschnitt
    AddrOf = 7,   // 0 7 Datenwort: Adresse im Datenabschnitt (Zeichenketten, Felder)
    FuncRef = 8,  // 0 8 Funktion x: Verweis auf eine Spielfunktion, x offen (immer 2, nur havenadd.sct)
};

struct ScriptExpr;

struct ScriptOperand {
    ScriptOperandKind kind = ScriptOperandKind::Var;
    bool negated = false;
    uint32_t value = 0;      // Var, AddrOf, Index: Datenwort; Call, FuncRef: Funktionsnummer; GameVar: Art (2, 4)
    uint32_t a = 0;          // GameVar: erstes Feld; FuncRef: zweiter Wert (offen)
    uint32_t b = 0;          // GameVar: zweites Feld
    uint32_t size = 0;       // GameVar: Bytezahl (immer 4)
    std::vector<ScriptExpr> args;  // Call: Argumente; Index: genau ein Ausdruck
};

// Glied eines Ausdrucks. Ein Ausdruck ist 0xfffffffd, Gliederzahl, Glieder; ausgewertet wird laut silver-sct in
// Lesereihenfolge (Vorrang der Operatoren offen).
enum class ScriptItemKind : uint32_t {
    Operand = 0,  // siehe ScriptOperand
    Int = 2,      // 2 Zahl
    Arith = 3,    // 3 op: 1 +, 2 -, 3 *, 4 /, 5 %, 6 |, 7 &
    Compare = 4,  // 4 op: 0 <=, 1 >=, 2 ==, 3 !=, 4 <, 5 >
    Logic = 6,    // 6 op: 0 &&, 1 ||, danach ein eigener Ausdruck als rechte Seite (eigener Befund, nicht in
                  // silver-sct beschrieben; vermutet: für Kurzschlussauswertung, nicht mitgezählt)
};

struct ScriptExprItem {
    ScriptItemKind kind = ScriptItemKind::Int;
    int32_t value = 0;  // Int: Zahl; Arith, Compare, Logic: Operatornummer
    ScriptOperand operand;
    std::vector<ScriptExpr> rhs;  // Logic: genau ein Ausdruck
};

struct ScriptExpr {
    std::vector<ScriptExprItem> items;
};

enum class ScriptStmtKind {
    Block,      // 0xfffffffc Länge: verschachtelter Block (nur lmetalon/black_in, siehe Script::parent)
    If,         // 1 0 Ausdruck Block
    Else,       // 1 1 Block, folgt auf If
    Return,     // 1 2
    While,      // 1 7 Ausdruck Block (laut silver-sct mit begrenzter Durchlaufzahl, nicht geprüft)
    Break,      // 1 8
    Switch,     // 1 9 Fallzahl Sonst 64 x Wert 64 x Sprung, Ausdruck, Block
    Call,       // Operand der Art Call als Anweisung
    RunScript,  // 0 1 Skriptnummer
    Assign,     // Ziel (Var, Index, GameVar), 7 op, ab op 2 ein Ausdruck
};

enum class ScriptAssignOp : uint32_t { Increment = 0, Decrement = 1, Set = 2, Add = 3, Subtract = 4, Or = 5, And = 6 };

// Fall eines Switch. Die Datei speichert Byteversätze ab dem Switch-Wort; der Leser rechnet sie in die Nummer der
// Anweisung im Switch-Block um (gleich body.size() heißt: am Blockende).
struct ScriptCase {
    int32_t value = 0;
    uint32_t stmt = 0;
};

struct ScriptStmt {
    ScriptStmtKind kind = ScriptStmtKind::Block;
    uint32_t word = 0;                 // Lage im Code (Wort ab Codebeginn)
    ScriptOperand target;              // Call: der Aufruf; Assign: das Ziel
    ScriptAssignOp assign = ScriptAssignOp::Set;
    uint32_t script = 0;               // RunScript: Skriptnummer
    ScriptExpr expr;                   // If, While, Switch: Bedingung; Assign ab Set: Wert
    std::vector<ScriptStmt> body;      // Block, If, Else, While, Switch
    std::vector<ScriptCase> cases;     // Switch
    int32_t default_stmt = -1;         // Switch: Anweisung des Sonst-Falls, -1 ohne
};

// Skript = Codeblock, dessen Beginn in der Skripttabelle steht. Laut silver-sct ist Skript 0 der Einstieg beim
// Laden, 1 läuft in jedem Takt, 2 beim Verlassen des Raums (vermutet, nicht geprüft).
struct Script {
    uint32_t word = 0;   // Beginn im Code
    uint32_t words = 0;  // Länge einschließlich Blockkopf
    int32_t parent = -1; // Skript, in dessen Block dieser Block liegt, sonst -1 (nur lmetalon/black_in: 8 Skripte
                         // stecken im Block von Skript 2, vermutet ein Fehler beim Übersetzen der Originalquelle)
    std::vector<ScriptStmt> body;
};

struct ScriptHeader {
    bool has_checksum = true;
    uint32_t checksum = 0;
    uint32_t script_count = 0;
    uint32_t code_offset = 0;
    uint32_t table_offset = 0;
    uint32_t data_size = 0;
    uint32_t data_offset = 0;
    uint32_t link_count = 0;
    uint32_t link_offset = 0;
    uint32_t end_offset = 0;
};

struct ScriptFile {
    ScriptHeader header;
    std::vector<Script> scripts;         // Reihenfolge der Skripttabelle (Index = Skriptnummer)
    std::vector<uint8_t> data;           // Datenabschnitt roh; Typen stehen nicht in der Datei (offen)
    std::vector<uint32_t> code_links;    // Verweise 0x40: Codewörter mit Datenindex, sortiert
    std::vector<uint32_t> data_links;    // Verweise 0xc0: Datenwörter mit Datenindex, sortiert

    uint32_t data_words() const { return uint32_t(data.size() / 4); }
    int32_t data_word(uint32_t word) const;
    // Nullterminierte Zeichenkette ab einem Datenwort (Zeichensatz vermutet Windows-1252).
    std::string data_string(uint32_t word) const;
};

// Bytesumme ab Offset 4 (Prüfsumme im ersten Wort).
uint32_t script_checksum(ByteView file);

// Liest eine .sct-Datei vollständig: Kopf, Skripte als Anweisungsbaum, Daten, Verweise. Wirft
// std::runtime_error mit Meldung, wenn Größen, Prüfsumme, Befehle oder Verweise nicht passen.
ScriptFile parse_script(ByteView file);

}  // namespace silver
