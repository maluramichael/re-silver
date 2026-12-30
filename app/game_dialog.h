#pragma once
#include <cstdint>
#include <vector>

#include "game/command.h"
#include "ui/dialog_box.h"

namespace silver {
class Surface;
namespace game {
class GameSession;
}

// Darstellung der Dialoge im Spiel (docs/module-dialoge.md): liest den Zustand aus GameSession::dialog() und zeigt
// die aktuelle Zeile mit ui::DialogPanel (Seiten, Sprecherfarbe, Ja/Nein), dazu die Gefährtenwahl ('+'). Bei
// Händlern ('$') zeigt es nichts, das Handelsfenster gehört GameItemsUi. Eingaben werden zu Commands (DialogNext,
// DialogAnswer, DialogHeroes); die Logik entscheidet. Seiten einer gesprochenen Zeile schalten im Verhältnis ihrer
// Zeichen zur Sprechdauer weiter (eigene Wahl), ein Klick oder die Leertaste blättert sofort (Handbuch S. 15).
class GameDialogView {
public:
    explicit GameDialogView(const ui::UiAssets& assets);

    // true, wenn ein Dialog die Eingabe dieses Bilds braucht (dann bekommt die Welt keinen Klick).
    bool update(const ui::UiInput& in, const game::GameSession& g, std::vector<game::Command>& out);
    void draw(Surface& s, const game::GameSession& g) const;
    // Einstellung Dialog (Settings::Dialogue): ohne Untertitel bleibt das Fenster bei gesprochenen Zeilen unsichtbar,
    // Fragen, Gefährtenwahl und Zeilen ohne Sprachdatei zeigen den Text weiter (sonst ginge es nicht weiter).
    void set_subtitles(bool on) { subtitles_ = on; }
    // Off: the text stays at the bottom, for pictures that cut off the upper rows of the 640x480 window.
    void set_at_speaker(bool on) { at_speaker_ = on; }
    bool shows_text(const game::GameSession& g) const;

    static constexpr ui::Rect kPicker{120, 150, 400, 150};

private:
    void sync(const game::GameSession& g);
    void follow_camera(const game::GameSession& g);
    ui::Rect portrait_rect(size_t i) const;
    ui::Rect tick_rect() const { return {kPicker.right() - 44, kPicker.bottom() - 38, 32, 30}; }

    const ui::UiAssets& assets_;
    ui::DialogPanel panel_;
    uint32_t serial_ = 0xffffffffu;
    bool subtitles_ = true;
    bool at_speaker_ = true;
    int scroll_x_ = 0, scroll_y_ = 0;  // camera when the box was placed
    std::vector<int32_t> picked_;
};

}  // namespace silver
