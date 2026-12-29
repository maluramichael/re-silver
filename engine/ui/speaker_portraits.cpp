#include "ui/speaker_portraits.h"

#include <iterator>

#include "ui/ui_assets.h"

namespace silver::ui {

namespace {

// Tabelle aus silver.exe 0x6bc730: die Stelle ist die Bildnummer. Stelle 0 ist der Rahmen, VILLAGER steht zweimal.
constexpr const char* kSpeakers[] = {
    "FRAME",    "DAVID",    "JUG",      "SILVER",   "FUGE",     "CAGEN",    "JENNIFER", "PROF_VEL", "PEDRO",
    "YELIMP",   "MANNY",    "SEKUNE",   "TYRONIS",  "IMPNERD",  "GRANDAD",  "PROFESS",  "REBELA",   "IMP",
    "WHITTLE",  "JANITOR",  "VILLAGER", "BUZUKI",   "REBEL",    "DEMONB",   "DUKE",     "OLDVILL",  "OLDWOMAN",
    "FRINK",    "OLDBEARD", "CLAY",     "RICHARD",  "WILLIAM",  "SGRUNT",   "FATBOB",   "JOHN",     "BEN",
    "TERRY",    "VILOWFAT", "VILLOW",   "VILLAGER", "VILLAGRB", "CHIARO",   "ICE",      "GUARD",    "VILLBOY",
    "VIVIENNE", "DRUNKWIZ", "MAYOR",    "FLATNOSE", "OTHIAS",   "ORACLE",   "JAG",      "GLASS",    "CAPTAIN",
    "BOATMAN",  "GANITOS",  "KHAN",     "NEMESIS",  "THADDEUS", "PRIEST",   "MOSS",     "MEDMONK",  "STIPE",
    "TAVMAN",   "CHRONICL", "SCRUTTOC", "DEADJOHN", "VILLOLD",  "APOCALYP", "JEREMIAH", "WEREWOLF", "ALBERT"};

}  // namespace

// Suche wie silver.exe 0x49eb20, die Ziffer streicht der Aufrufer im Dialoglader (0x49fb00): VILLAGER2 ist VILLAGER.
int speaker_portrait(const std::string& speaker) {
    std::string name = speaker;
    if (!name.empty() && name.back() >= '0' && name.back() <= '9') name.pop_back();
    for (int frame = 1; frame < int(std::size(kSpeakers)); ++frame)
        if (equals_nocase(name, kSpeakers[frame])) return frame;
    return -1;
}

}  // namespace silver::ui
