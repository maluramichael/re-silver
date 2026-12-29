#pragma once
#include <string>

namespace silver {
class GameData;
}

namespace silver::ui {

// re-silvers eigene Texte (alles, was nicht aus den Spieldaten kommt). Sprache aus silver/language (belegt an GOG
// 1.23: "German", "English", "Russian"): die deutsche Fassung zeigt Deutsch, jede andere Englisch. Fehlt die Datei,
// gilt Deutsch.
enum class Lang { German, English, Russian };
Lang parse_language(const std::string& file);
Lang game_language(const GameData& data);

// Die russischen Schriften zeigen an den Stellen von u und v die Buchstaben ю und я (belegt durch Ansicht,
// docs/module-oberflaeche.md). Eigene Texte nehmen dort diese beiden freien Codes, Font baut die Bilder dazu.
constexpr unsigned char kLatinU = 0x81, kLatinV = 0x8d;
// text, so wie die Schriften dieser Fassung ihn als lateinische Buchstaben zeigen.
std::string latin(Lang lang, std::string text);

enum class Own {
    Defaults,
    Controls,
    Classic,
    Modern,
    Damaged,
    DamagedFile,
    PlayTime,
    SaveName,
    SaveFailed,
    LoadFailed,
    Merchant,
    GoodsLater,
    NoBuying,
    Companions,
    NoCompanions,
    ErrorBox,
    Coop,
    CoopName,
    CoopFigure,
    CoopHost,
    CoopNewGame,
    CoopSavedGame,
    CoopOpen,
    CoopClose,
    CoopJoin,
    CoopAddress,
    CoopSearching,
    CoopGuests,
    CoopNobody,
    CoopConnecting,
    CoopNoAnswer,
    CoopVersion,
    CoopFull,
    CoopLost,
    CoopPort,
    CoopWaiting,
    CoopPaused,
    Count
};

struct OwnText {
    Own id;
    const char* de;  // Latin-1 wie die Schriften
    const char* en;  // ASCII
};
// Eintrag der Tabelle zu id.
const OwnText& own_entry(Own id);

// Zum Zeichnen mit den Schriften des Spiels.
std::string own_text(Own id, Lang lang);

}  // namespace silver::ui
