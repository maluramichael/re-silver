#pragma once
#include <map>
#include <memory>
#include <string>

#include "assets/dialog.h"
#include "assets/image.h"
#include "ui/font.h"
#include "ui/own_text.h"
#include "ui/sprite_set.h"

namespace silver {
class GameData;
}

namespace silver::ui {

// Texte der Oberfläche aus levels/global/global/global.eng (belegt): das Ereignis MENU listet 313 Themen (ORACLE
// doppelt), 309 davon haben genau eine Antwort gleichen Namens, deren Text die deutsche Beschriftung ist (START
// "Neues Spiel", LOAD "Laden", OPTIONS "Optionen", QUIT "Spiel beenden", REB_CAMP "Rebellenlager" usw.).
// Nachschlagen geht über den Antwortnamen (alle 425 Antworten der Datei).
class UiStrings {
public:
    UiStrings() = default;
    explicit UiStrings(const Dialog& global);
    // Text zum Namen; fehlt er, der Name selbst (sichtbar statt leer).
    std::string get(const std::string& key) const;
    bool has(const std::string& key) const { return texts_.count(key) != 0; }
    size_t size() const { return texts_.size(); }

private:
    std::map<std::string, std::string> texts_;
};

// Alles, was die Oberfläche aus dem Spielverzeichnis braucht, einmal geladen.
class UiAssets {
public:
    explicit UiAssets(const GameData& data);

    const GameData& data() const { return data_; }
    const Palette& palette() const { return fixed_; }  // fixed.pal: Farben aller SPR
    const Palette& options_palette() const { return options_; }
    // sprites/<name>.spr, beim ersten Zugriff geladen.
    const SpriteSet& sprites(const std::string& name) const;
    const Font& font(const std::string& name) const;
    // Palette für Text in einer Sprecherfarbe (zwischengespeichert).
    const Palette& text_palette(TextColor c) const;
    const UiStrings& strings() const { return strings_; }
    // Sprache der Fassung und eigene Texte dazu (ui/own_text.h).
    Lang lang() const { return lang_; }
    std::string own(Own id) const { return own_text(id, lang_); }

private:
    const GameData& data_;
    Palette fixed_;
    Palette options_;
    UiStrings strings_;
    Lang lang_ = Lang::German;
    mutable std::map<std::string, std::unique_ptr<SpriteSet>> sprites_;
    mutable std::map<std::string, std::unique_ptr<Font>> fonts_;
    mutable std::map<int, std::unique_ptr<Palette>> text_palettes_;
};

// Vergleich ohne Groß-/Kleinschreibung (Skripte rufen "S_DvdJan", die ENG heißt "S_DVDJAN").
bool equals_nocase(const std::string& a, const std::string& b);

}  // namespace silver::ui
