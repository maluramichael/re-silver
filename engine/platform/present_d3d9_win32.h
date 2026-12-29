#pragma once
// Bildausgabe über Direct3D 9, nur zum Anzeigen (Karte #3299, Meilenstein 9): das Bild entsteht weiter im
// Software-Renderer, Direct3D skaliert es auf der Grafikkarte (Punkt oder bilinear) und zeigt es im Fenster. Wie in den
// Nachbauten (re-playbook Abschnitt 3) wird d3d9.dll zur Laufzeit geladen, es gibt kein d3d9.lib und kein D3DX; fehlt
// DirectX 9 oder ein Gerät, liefert create() nichts samt Grund, und das Fenster zeichnet weiter mit GDI.
//
// Immer ein Fenstergerät: auch das "exklusive" Vollbild stellt den Bildschirmmodus über ChangeDisplaySettings um
// (window.cpp), Direct3D folgt nur der Fenstergröße.
#include <windows.h>

#include <memory>
#include <string>

#include "gfx/surface.h"
#include "gfx/viewport.h"
#include "re/perf.h"

namespace silver {

class D3d9Presenter {
public:
    // hwnd: Fenster, in das gezeigt wird. Ohne Gerät nullptr und in error der Grund.
    static std::unique_ptr<D3d9Presenter> create(HWND hwnd, std::string& error);
    ~D3d9Presenter();
    D3d9Presenter(const D3d9Presenter&) = delete;
    D3d9Presenter& operator=(const D3d9Presenter&) = delete;
    D3d9Presenter(D3d9Presenter&&) = delete;
    D3d9Presenter& operator=(D3d9Presenter&&) = delete;

    // Zeigt s in r (aus fit_view, darf über den Rand ragen) im Fenster der Größe client, Rest schwarz.
    // smooth: bilinear, sonst Punkt (Pixel bleiben Pixel). false: nichts gezeigt, entweder gerade nicht möglich
    // (minimiert, Bildschirm gesperrt, Gerät verloren, dann weiter versuchen) oder dauerhaft (failed()).
    bool present(const Surface& s, const ViewRect& r, const SIZE& client, bool smooth);
    // The performance display the next present draws over the picture (nullptr: none).
    void set_overlay(const re::perf::Image* overlay);
    // Inhalt der Zeichenfläche nach dem letzten present (Größe des Fensters), für Tests.
    bool read_back(Surface& out);

    bool failed() const;                 // dauerhaft unbrauchbar: GDI nehmen
    const std::string& error() const;    // Grund von failed()
    const std::string& adapter() const;  // Name der Grafikkarte

private:
    D3d9Presenter();
    struct Impl;
    std::unique_ptr<Impl> d_;
};

}  // namespace silver
