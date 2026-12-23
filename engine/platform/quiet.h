// SPDX-License-Identifier: Apache-2.0
// Die einzige Stelle, an der ein Fenster auftaucht oder eine Meldung erscheint. Unbeaufsichtigt (SILVER_BACKGROUND)
// landet ein Hauptfenster außerhalb aller Bildschirme, und Meldungen, Dialoge und Fehlerfenster von Windows entfallen.
// tests/test_quiet.cpp verbietet die Aufrufe anderswo.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdlib>

#include <re/background.h>

namespace silver::quiet {

inline bool on() {
    return re::background_mode("SILVER_BACKGROUND");
}

// Am Programmanfang: im Hintergrund kein Fehlerfenster bei Absturz, fehlender DLL oder fehlendem Datenträger.
inline void no_error_dialogs() {
    if (on()) SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
}

// Für Schalter, die einen Lauf unbeaufsichtigt machen (-shot, -background): gilt auch für Kindprozesse.
inline void enter() {
    _putenv_s("SILVER_BACKGROUND", "1");
    no_error_dialogs();
}

// Für Kindprozesse, denen jemand zusieht (Play im Launcher): auch -shot, -quit oder -input verstecken das Spiel dann
// nicht (hides_window, start_mode.h). Ein versteckter Lauf bleibt versteckt.
inline void stay_visible() {
    if (!on()) _putenv_s("SILVER_BACKGROUND", "0");
}

// Statt ShowWindow. Unterfenster bleiben, wie sie sind: ein Hauptfenster außerhalb der Bildschirme verdeckt sie mit.
inline void show(HWND wnd, int cmd) {
    if (on() && cmd != SW_HIDE && GetAncestor(wnd, GA_ROOT) == wnd) {
        SetWindowPos(wnd, HWND_BOTTOM, re::kBackgroundPos, re::kBackgroundPos, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
        if (cmd != SW_SHOWMINNOACTIVE) cmd = SW_SHOWNOACTIVATE;
    }
    ShowWindow(wnd, cmd);
}

// Statt MessageBox. Ohne Aufsicht gilt jede Frage als verneint.
inline int message(HWND owner, const wchar_t* text, const wchar_t* title, UINT type) {
    return on() ? IDNO : MessageBoxW(owner, text, title, type);
}

inline int message(HWND owner, const char* text, const char* title, UINT type) {
    return on() ? IDNO : MessageBoxA(owner, text, title, type);
}

// Statt DialogBox.
inline INT_PTR dialog(HINSTANCE inst, const wchar_t* resource, DLGPROC proc) {
    return on() ? -1 : DialogBoxW(inst, resource, nullptr, proc);
}

}  // namespace silver::quiet
