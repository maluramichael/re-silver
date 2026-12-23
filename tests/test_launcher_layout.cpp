// Every control of every launcher tab lies inside the tab area, shows its whole text and covers no other one
// (SIL-5951). Starts the real
// re-silver-launcher.exe off screen (-background) and reads the window positions from outside.
// Filter: launcher_layout
#include <windows.h>
#include <commctrl.h>

#include <string>
#include <vector>

#include "check.h"

using silver::test::check;

namespace {

// Control ids of launcher/launcher.cpp: the tab control and the three buttons below it.
constexpr int kTab = 100;
constexpr int kPlay = 132;
constexpr int kExit = 134;
constexpr DWORD kWaitMs = 60000;  // an AddressSanitizer build starts slowly

struct Control {
    HWND wnd;
    RECT rect;
};

std::wstring launcher_exe() {
    wchar_t self[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    const std::wstring path = self;
    return path.substr(0, path.find_last_of(L'\\') + 1) + L"re-silver-launcher.exe";
}

bool answers(HWND wnd, UINT message, WPARAM wp, LRESULT* result = nullptr) {
    DWORD_PTR out = 0;
    const bool ok = SendMessageTimeoutW(wnd, message, wp, 0, SMTO_NORMAL, kWaitMs, &out) != 0;
    if (result) *result = LRESULT(out);
    return ok;
}

// The launcher window of this process, once it is shown (controls filled) and runs its message loop.
HWND launcher_window(DWORD process) {
    const DWORD start = GetTickCount();  // GetTickCount64 is not on XP
    while (GetTickCount() - start < kWaitMs) {
        for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"ReSilverLauncher", nullptr)) != nullptr;) {
            DWORD owner = 0;
            GetWindowThreadProcessId(w, &owner);
            if (owner == process && IsWindowVisible(w) && answers(w, WM_NULL, 0)) return w;
        }
        Sleep(50);
    }
    return nullptr;
}

// The shown controls of the current page: direct children without the tab control and the buttons.
std::vector<Control> page_controls(HWND window) {
    std::vector<Control> out;
    for (HWND c = GetWindow(window, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
        const int id = GetDlgCtrlID(c);
        if (id == kTab || (id >= kPlay && id <= kExit) || !IsWindowVisible(c)) continue;
        Control control = {c, {}};
        GetWindowRect(c, &control.rect);
        out.push_back(control);
    }
    return out;
}

std::string name(const Control& c) {
    wchar_t text[64] = {};
    GetWindowTextW(c.wnd, text, 64);
    std::string out = "id " + std::to_string(GetDlgCtrlID(c.wnd)) + " '";
    for (const wchar_t* t = text; *t; ++t) out += *t < 128 ? char(*t) : '?';
    return out + "'";
}

// The text of a label or check box does not fit: a static wraps it and cuts off the second line. Rectangles and font
// share one scale, whether an earlier case has made this process DPI aware or not.
std::string text_cut(const Control& c) {
    wchar_t cls[16] = {};
    GetClassNameW(c.wnd, cls, 16);
    const bool label = lstrcmpiW(cls, L"Static") == 0;
    const bool box =
        lstrcmpiW(cls, L"Button") == 0 && (GetWindowLongW(c.wnd, GWL_STYLE) & BS_TYPEMASK) == BS_AUTOCHECKBOX;
    if (!label && !box) return "";
    wchar_t text[256] = {};
    GetWindowTextW(c.wnd, text, 256);
    NONCLIENTMETRICSW metrics = {};
    metrics.cbSize = sizeof(metrics);
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
    HDC dc = GetDC(nullptr);
    HFONT font = CreateFontIndirectW(&metrics.lfMessageFont);
    HGDIOBJ old = SelectObject(dc, font);
    RECT need = {0, 0, c.rect.right - c.rect.left, 0};
    DrawTextW(dc, text, -1, &need, DT_CALCRECT | (label ? DT_WORDBREAK : DT_SINGLELINE));
    SelectObject(dc, old);
    DeleteObject(font);
    ReleaseDC(nullptr, dc);
    constexpr LONG kBox = 16;  // the square and the gap before the text of a check box
    const LONG width = c.rect.right - c.rect.left, height = c.rect.bottom - c.rect.top;
    // A line may be a pixel higher than its label (150 %), a second line adds far more than a quarter.
    if (label ? need.bottom <= height + height / 4 : need.right + kBox <= width) return "";
    return "needs " + std::to_string(need.right) + "x" + std::to_string(need.bottom) + ", has " +
           std::to_string(width) + "x" + std::to_string(height);
}

// What is wrong with the shown page: controls outside `area`, cut off text, and pairs that cover each other.
std::string page_problems(const std::vector<Control>& controls, const RECT& area) {
    std::string out;
    for (size_t i = 0; i < controls.size(); ++i) {
        const RECT& r = controls[i].rect;
        if (r.left < area.left || r.top < area.top || r.right > area.right || r.bottom > area.bottom)
            out += "\n     outside the tab: " + name(controls[i]) + " by " + std::to_string(r.bottom - area.bottom) +
                   " px at the bottom";
        const std::string cut = text_cut(controls[i]);
        if (!cut.empty()) out += "\n     text cut off: " + name(controls[i]) + " " + cut;
        for (size_t k = i + 1; k < controls.size(); ++k) {
            RECT both = {};
            if (IntersectRect(&both, &r, &controls[k].rect))
                out += "\n     overlap: " + name(controls[i]) + " and " + name(controls[k]);
        }
    }
    return out;
}

void check_pages(HWND window) {
    HWND tab = GetDlgItem(window, kTab);
    LRESULT pages = 0;
    check(tab && answers(tab, TCM_GETITEMCOUNT, 0, &pages) && pages >= 8, "the launcher shows its tabs");
    check(!FindWindowExW(tab, nullptr, L"msctls_updown32", nullptr), "all tab titles fit, no scroll arrows");
    RECT area = {};
    GetWindowRect(tab, &area);
    area.top += (area.bottom - area.top) / 25;  // the row of tab titles
    for (int page = 0; page < int(pages); ++page) {
        answers(tab, TCM_SETCURFOCUS, WPARAM(page));
        const std::vector<Control> controls = page_controls(window);
        const std::string problems = page_problems(controls, area);
        check(!controls.empty() && problems.empty(), "tab " + std::to_string(page) + ": " +
                                                         std::to_string(controls.size()) +
                                                         " controls inside, complete and apart" + problems);
    }
}

}  // namespace

SILVER_TEST(launcher_layout) {
    const std::wstring exe = launcher_exe();
    std::wstring line = L"\"" + exe + L"\" -background -quit 120";
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    const bool started =
        CreateProcessW(exe.c_str(), &line[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi) != 0;
    check(started, "re-silver-launcher.exe lies next to silver_test.exe and starts");
    if (!started) return;
    HWND window = launcher_window(pi.dwProcessId);
    check(window != nullptr, "the launcher window appears");
    if (window) check_pages(window);
    TerminateProcess(pi.hProcess, 0);
    WaitForSingleObject(pi.hProcess, kWaitMs);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}
