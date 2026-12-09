#pragma once
// Reiter "Mods" des Launchers (docs/launcher.md, docs/modding.md): alle Ordner unter <exe>/mods mit Haken, Reihenfolge
// (oben gewinnt), Beschreibung, Konflikte und Hinweise ("needs Lua API 2"). Schreibt mods/load_order.txt. Die Liste
// kommt aus dem Ordner, ein neuer Mod erscheint ohne Änderung der Engine; es gibt keinen fest eingebauten Haken je
// Mod. Die Logik (Lesen, Konflikte, Schreiben) liegt in engine/mods/mod_set.h und wird von silver_test geprüft, hier
// steht nur das Fenster.
#include <windows.h>
#include <commctrl.h>

#include <string>
#include <vector>

#include "mods/mod_set.h"

namespace silver::launcher {

enum ModsId : int {
    IDC_MODS_LIST = 700,
    IDC_MODS_UP,
    IDC_MODS_DOWN,
    IDC_MODS_REFRESH,
    IDC_MODS_FOLDER,
    IDC_MODS_DETAILS,
    IDC_MODS_CONFLICTS,
    IDC_MODS_HINT
};

class ModsTab {
public:
    // Legt die Bedienelemente als Kinder von parent an (Koordinaten wie die der anderen Reiter, in Pixeln bei 96 dpi)
    // und liefert sie, damit der Reiter sie zeigt und verschiebt.
    std::vector<HWND> create(HWND parent, HFONT font, int dpi);
    // Liest <exe>/mods neu.
    void reload();
    // Original-Modus: die Liste ist grau und gilt nicht (Settings::original_mode).
    void set_original_mode(bool original);
    // Knöpfe; true, wenn die Nachricht dem Reiter gehörte.
    bool on_command(int id);
    // WM_NOTIFY der Liste; liefert das Ergebnis für das Fenster (Farben für nicht ladbare Mods).
    LRESULT on_notify(LPARAM lp);
    // Schreibt mods/load_order.txt. Ohne Mods und ohne vorhandene Datei bleibt der Ordner unberührt. false bei Fehler.
    bool save() const;
    const std::vector<mods::ModInfo>& mods() const { return mods_; }

private:
    // Ein Bedienelement: Klasse, Text, Stil, Lage und Größe (Pixel bei 96 dpi), Kennung.
    struct Control {
        const wchar_t* cls;
        const wchar_t* text;
        DWORD style;
        int x, y, w, h, id;
    };
    HWND add(const Control& c);
    void add_columns();
    void populate(int select);
    void show_details();
    void show_conflicts();
    void changed(int index);
    int selected() const;
    int px(int v) const;

    HWND parent_ = nullptr, list_ = nullptr, up_ = nullptr, down_ = nullptr;
    HFONT font_ = nullptr;
    int dpi_ = 96;
    bool original_ = false, populating_ = false;
    std::string dir_;
    std::vector<mods::ModInfo> mods_;
    std::vector<HWND> controls_;
};

}  // namespace silver::launcher
