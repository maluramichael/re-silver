#pragma once
#include <string>
#include <vector>

#include "core/bytes.h"

namespace silver {

// Ablaufprogramm des Abspann-Bildschirms (docs/module-ablauf.md). Die Texte (Namen der Beteiligten) stehen als
// Zeichenketten in der silver.exe des Spielers und werden zur Laufzeit gelesen, im Repository steht keiner.
//
// Belegt an der GOG-Exe 1.23 (SHA-256 0fa0b607...), Zeichner 0x49b340, Test credits_exe: im Datenabschnitt stehen
//   +0x000  Wortzahl je Befehl 0..5: 1 1 2 2 2 0 (0x6bb0f8)
//   +0x018  Bildtabelle, 7 Wörter je Eintrag: Name (Datei in levels/credit), x, y, 4 Laufzeitfelder; Name 0 am Ende
//   +0x138  Programm aus Wörtern (0x6bb230): Werte über 5 sind Zeiger auf eine Textzeile, sonst ein Befehl.
// Gesucht wird die Folge der Wortzahlen, nicht eine feste Adresse.
struct CreditsOp {
    enum class Kind {
        NewLine = 0,  // eine Zeile weiter
        Centre = 1,   // folgende Texte mittig
        Colour = 2,   // arg: erster Palettenplatz der Schrift
        Column = 3,   // arg: x der folgenden Texte
        Picture = 4,  // arg: Eintrag der Bildtabelle, -1 alles ausblenden
        End = 5,      // Ende, sobald diese Stelle oben hinausgewandert ist
        Text = 6,     // Textzeile (Windows-1252)
    };
    Kind kind = Kind::NewLine;
    int arg = 0;
    std::string text;
};

// x, y: Werte der Bildtabelle. Die GOG-Exe liest sie nicht (keine Referenz auf 0x6bb114/0x6bb118); dass sie die
// Lage des Bilds auf dem Schirm sind, ist vermutet (die kleinen Bilder schließen damit am Rand ab). Dagegen spricht die
// Kamera, die 0x49b570 setzt: x = (Breite - 640) / 2, y = 0 (mittig, oben). Offen, docs/module-ablauf.md.
struct CreditsPicture {
    std::string file;  // Name unter levels/credit
    int x = 0, y = 0;
};

struct CreditsScript {
    std::vector<CreditsPicture> pictures;
    std::vector<CreditsOp> ops;  // endet mit End
};

// Liest Bildtabelle und Programm aus dem Inhalt einer silver.exe. Wirft std::runtime_error, wenn die Datei kein
// PE32 ist oder die Tabellen nicht passen (andere Fassung). Die Meldung enthält keinen Text aus der Exe.
CreditsScript parse_exe_credits(ByteView exe);

// Ersatz ohne lesbare Exe: nur die neun Bilder nacheinander, ohne Text. Reihenfolge und Lage wie in der Tabelle der
// GOG-Exe, die Abstände sind eigene Wahl.
CreditsScript pictures_only_credits();

}  // namespace silver
