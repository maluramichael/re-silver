#include "ui/own_text.h"

#include <cctype>

#include "assets/game_data.h"
#include "core/file.h"

namespace silver::ui {

namespace {

constexpr OwnText kOwnTexts[static_cast<int>(Own::Count)] = {
    {Own::Defaults, "Standard", "Defaults"},
    {Own::Controls, "Steuerung", "Controls"},
    {Own::Classic, "Klassisch", "Classic"},
    {Own::Modern, "Modern", "Modern"},
    {Own::Damaged,
     "(besch\xE4"
     "digt)",
     "(damaged)"},
    {Own::DamagedFile,
     "Datei besch\xE4"
     "digt",
     "File is damaged"},
    {Own::PlayTime, "Spielzeit ", "Play time "},
    // Vorschlag für den Namen eines Stands; er steht so in der Datei, darum ohne u und v.
    {Own::SaveName, "Spielstand ", "Game "},
    // Deutsch zeigt die Meldung der Ausnahme selbst (app/game_shell.cpp).
    {Own::SaveFailed, "Speichern fehlgeschlagen, siehe silver.log", "Saving failed, see silver.log"},
    {Own::LoadFailed, "Laden fehlgeschlagen, siehe silver.log", "Loading failed, see silver.log"},
    {Own::Merchant, "H\xe4ndler", "Merchant"},
    {Own::GoodsLater, "Die Waren kommen mit den Gegenst\xe4nden.", "The goods come with the items."},
    {Own::NoBuying, "(Platzhalter: noch kein Kauf m\xf6glich)", "(Placeholder: buying is not possible yet)"},
    {Own::Companions, "Gef\xe4hrten (Klick w\xe4hlt, Haken best\xe4tigt)",
     "Companions (click to pick, tick to confirm)"},
    {Own::NoCompanions, "Keine Gef\xe4hrten im Raum.", "No companions in this room."},
    // Windows-Meldung (UTF-8), nicht die Spielschrift; Deutsch zeigt nur die Meldung der Ausnahme.
    {Own::ErrorBox, "", "re-silver stopped because of an error. Details are in silver.log.\n\nTechnical detail:\n"},
};

}  // namespace

const OwnText& own_entry(Own id) {
    return kOwnTexts[static_cast<int>(id)];
}

Lang parse_language(const std::string& file) {
    std::string word;
    for (const char c : file) {
        if (std::isalpha(static_cast<unsigned char>(c)))
            word += char(std::tolower(static_cast<unsigned char>(c)));
        else if (!word.empty())
            break;
    }
    if (word.empty() || word == "german") return Lang::German;
    return word == "russian" ? Lang::Russian : Lang::English;
}

Lang game_language(const GameData& data) {
    const std::string path = data.path("language");
    if (!file_exists(path)) return Lang::German;
    const std::vector<uint8_t> raw = read_file(path);
    return parse_language(std::string(raw.begin(), raw.end()));
}

std::string latin(Lang lang, std::string text) {
    if (lang == Lang::Russian)
        for (char& c : text) {
            if (c == 'u') c = char(kLatinU);
            if (c == 'v') c = char(kLatinV);
        }
    return text;
}

std::string own_text(Own id, Lang lang) {
    const OwnText& t = own_entry(id);
    return lang == Lang::German ? std::string(t.de) : latin(lang, t.en);
}

}  // namespace silver::ui
