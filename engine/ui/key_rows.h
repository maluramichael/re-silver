#pragma once
#include <functional>
#include <string>
#include <vector>

namespace silver::ui {

// Seite "Tastatur konfigurieren" des Optionsmenüs (Karte #3386): Beschriftung und Vorgabetaste je Aktion, Name einer
// Taste, ob eine Taste belegbar ist. Die Spiellogik liefert sie (game/settings.h), das Menü kennt keine Tastenliste.
struct KeyRows {
    std::vector<std::string> labels;
    std::vector<int> defaults;
    std::function<std::string(int)> name;
    std::function<bool(int)> bindable;
};

}  // namespace silver::ui
