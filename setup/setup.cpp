// re-silver-setup.exe: installiert re-silver für Tester ohne Build-Umgebung (docs/installer.md).
//   re-silver-setup.exe                         Fenster: Silver-Ordner wählen, Installieren, Deinstallieren
//   re-silver-setup.exe /S /game <ordner> [/dir <ordner>] [/desktop] [/force]   still installieren
//                                  (/dir: Zielordner statt %LOCALAPPDATA%\Programs\re-silver, /force: auch unbekannte
//                                  Fassung)
//   re-silver-setup.exe /S /uninstall           still deinstallieren
// Exitcodes still: 0 ok, 1 Fehler, 2 unbekannte Fassung ohne /force, 3 keine Spieldaten im Ordner.
// Installiert wird nur für den angemeldeten Benutzer, vorbelegt nach %LOCALAPPDATA%\Programs\re-silver (oder dorthin,
// wo die letzte Installation liegt), ohne Adminrechte:
// re-silver.exe schreibt silver.log, silver.ini und saves\ neben sich, das muss beschreibbar sein. Der Ordner des
// Spiels wird nur gelesen, er darf auch unter Program Files liegen. Protokoll: %TEMP%\re-silver-setup.log.
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <cstdio>
#include <string>
#include <vector>

#include "game_check.h"
#include "platform/quiet.h"
#include "resource.h"
#include "self_delete.h"

#ifndef RESILVER_VERSION
#define RESILVER_VERSION "dev"
#endif

using namespace silver::setup;

namespace {

const wchar_t kUninstallKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\re-silver";
const wchar_t kExeName[] = L"re-silver.exe";
const wchar_t kSetupName[] = L"re-silver-setup.exe";
const wchar_t kLauncherName[] = L"re-silver-launcher.exe";
const wchar_t kLinkName[] = L"re-silver.lnk";

bool g_quiet = false;

std::wstring widen(const char* s) {
    std::wstring w;
    while (*s) w += wchar_t(static_cast<unsigned char>(*s++));
    return w;
}

void note(const std::wstring& line) {
    wchar_t tmp[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, tmp)) return;
    FILE* f = _wfopen((std::wstring(tmp) + L"re-silver-setup.log").c_str(), L"a, ccs=UTF-8");
    if (!f) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fwprintf(f, L"%04u-%02u-%02u %02u:%02u:%02u %ls\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
             line.c_str());
    fclose(f);
}

std::wstring folder(int csidl) {
    wchar_t buf[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, csidl | CSIDL_FLAG_CREATE, nullptr, SHGFP_TYPE_CURRENT, buf))) return L"";
    return buf;
}

// Leer, wenn LOCALAPPDATA nicht zu ermitteln ist: nie relativ zur Laufwerkswurzel installieren (#3291).
std::wstring default_dir() {
    const std::wstring base = folder(CSIDL_LOCAL_APPDATA);
    return base.empty() ? L"" : base + L"\\Programs\\re-silver";
}
std::wstring start_menu_dir() {
    return folder(CSIDL_PROGRAMS) + L"\\re-silver";
}
std::wstring desktop_link() {
    return folder(CSIDL_DESKTOPDIRECTORY) + L"\\" + kLinkName;
}

std::wstring self_path() {
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return buf;
}

bool exists(const std::wstring& p) {
    return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// Ordner für -data "<ordner>": ein Backslash vor dem schließenden Anführungszeichen würde es maskieren.
std::wstring data_arg(std::wstring dir) {
    if (!dir.empty() && dir.back() == L'\\') dir += L'.';
    return L"-shell -data \"" + dir + L"\"";
}

std::wstring trimmed(std::wstring s) {
    while (!s.empty() && (s.back() == L' ' || s.back() == L'"')) s.pop_back();
    while (!s.empty() && (s.front() == L' ' || s.front() == L'"')) s.erase(0, 1);
    return s;
}

std::wstring reg_get(const wchar_t* name) {
    HKEY key;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kUninstallKey, 0, KEY_READ, &key) != ERROR_SUCCESS) return L"";
    wchar_t buf[MAX_PATH] = {};
    DWORD size = sizeof(buf) - sizeof(wchar_t), type = 0;
    LONG r = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(buf), &size);
    RegCloseKey(key);
    return r == ERROR_SUCCESS && type == REG_SZ ? buf : L"";
}

// Wo die letzte Installation liegt (Apps-Eintrag), sonst der Standardordner.
std::wstring registered_dir() {
    const std::wstring dir = reg_get(L"InstallLocation");
    return dir.empty() ? default_dir() : dir;
}

bool write_payload(const std::wstring& path, int id = IDR_PAYLOAD) {
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));  // RT_RCDATA
    HGLOBAL h = res ? LoadResource(nullptr, res) : nullptr;
    const void* data = h ? LockResource(h) : nullptr;
    DWORD size = res ? SizeofResource(nullptr, res) : 0;
    if (!data || !size) return false;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = WriteFile(f, data, size, &written, nullptr) && written == size;
    CloseHandle(f);
    return ok;
}

bool make_link(const std::wstring& lnk, const std::wstring& target, const std::wstring& args,
               const std::wstring& workdir, const std::wstring& icon) {
    IShellLinkW* sl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                reinterpret_cast<void**>(&sl))))
        return false;
    sl->SetPath(target.c_str());
    sl->SetArguments(args.c_str());
    sl->SetWorkingDirectory(workdir.c_str());
    sl->SetIconLocation(icon.c_str(), 0);
    sl->SetDescription(L"Silver with the re-silver engine");
    IPersistFile* pf = nullptr;
    bool ok = SUCCEEDED(sl->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&pf))) &&
              SUCCEEDED(pf->Save(lnk.c_str(), TRUE));
    if (pf) pf->Release();
    sl->Release();
    return ok;
}

void reg_set(HKEY key, const wchar_t* name, const std::wstring& value) {
    RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                   // NOLINTNEXTLINE(bugprone-misplaced-widening-cast): size_t und DWORD sind hier beide 32 Bit.
                   DWORD((value.size() + 1) * sizeof(wchar_t)));
}

void reg_set(HKEY key, const wchar_t* name, DWORD value) {
    RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

// Installiert re-silver für den Spielordner game nach target. Fehlertext in err.
bool install(const std::wstring& game, const std::wstring& target, bool desktop, std::wstring& err) {
    std::wstring dir = target;
    while (dir.size() > 3 && dir.back() == L'\\') dir.pop_back();
    if (!is_full_path(dir)) {
        err = L"Choose a full folder path for the installation (for example C:\\Games\\re-silver).";
        return false;
    }
    note(L"Installieren nach " + dir + L", Spiel " + game);
    if (SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr) != ERROR_SUCCESS && !exists(dir)) {
        err = L"Could not create " + dir + L".";
        return false;
    }
    const std::wstring exe = dir + L"\\" + kExeName;
    if (!write_payload(exe)) {
        err = L"Could not write " + exe + L". Is re-silver still running? Close it and try again.";
        return false;
    }
    // Launcher (Einstellungen und Startschalter): die Verknüpfungen zeigen auf ihn. Er liest den Spielordner aus
    // launcher.ini, die das Setup nur anlegt, wenn es sie noch nicht gibt (die Wahl des Spielers bleibt).
    const std::wstring launcher = dir + L"\\" + kLauncherName;
    if (!write_payload(launcher, IDR_LAUNCHER)) {
        err = L"Could not write " + launcher + L". Is the launcher still running? Close it and try again.";
        return false;
    }
    if (!write_payload(dir + L"\\LICENSE.txt", IDR_LICENSE) || !write_payload(dir + L"\\NOTICE.txt", IDR_NOTICE)) {
        err = L"Could not write the license files to " + dir + L".";
        return false;
    }
    const std::wstring launcher_ini = dir + L"\\launcher.ini";
    if (!exists(launcher_ini)) {
        make_unicode_ini(launcher_ini, IniUse::Write);  // a game folder outside the code page survives
        WritePrivateProfileStringW(L"launcher", L"game", game.c_str(), launcher_ini.c_str());
    }
    // Kopie des Setups zum Deinstallieren (Apps-Eintrag). Läuft das Setup schon von dort, bleibt es.
    const std::wstring setup = dir + L"\\" + kSetupName;
    if (lstrcmpiW(self_path().c_str(), setup.c_str()) != 0 && !CopyFileW(self_path().c_str(), setup.c_str(), FALSE)) {
        err = L"Could not write " + setup + L".";
        return false;
    }
    // Eigenes Icon aus re-silver.exe (app/silver.rc), damit man die Engine vom Original unterscheidet.
    const std::wstring& icon = exe;
    const std::wstring args = data_arg(game);
    const std::wstring menu = start_menu_dir();
    SHCreateDirectoryExW(nullptr, menu.c_str(), nullptr);
    if (!make_link(menu + L"\\" + kLinkName, launcher, L"", dir, icon)) {
        err = L"Could not create the Start menu shortcut.";
        return false;
    }
    if (desktop && !make_link(desktop_link(), launcher, L"", dir, icon)) {
        err = L"Could not create the desktop shortcut.";
        return false;
    }
    HKEY key;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kUninstallKey, 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr) ==
        ERROR_SUCCESS) {
        reg_set(key, L"DisplayName", L"re-silver");
        reg_set(key, L"DisplayVersion", widen(RESILVER_VERSION));
        reg_set(key, L"Publisher", L"re-silver");
        reg_set(key, L"DisplayIcon", icon);
        reg_set(key, L"InstallLocation", dir);
        reg_set(key, L"UninstallString", L"\"" + setup + L"\" /uninstall");
        reg_set(key, L"QuietUninstallString", L"\"" + setup + L"\" /S /uninstall");
        reg_set(key, L"SilverDir", game);
        reg_set(key, L"NoModify", 1);
        reg_set(key, L"NoRepair", 1);
        RegCloseKey(key);
    }
    note(L"installiert, Verknüpfung: \"" + exe + L"\" " + args);
    return true;
}

// Entfernt Programm, Verknüpfungen und Apps-Eintrag. saves\ und silver.ini bleiben (Spielstände des Spielers).
bool uninstall(std::wstring& err) {
    const std::wstring dir = registered_dir();
    note(L"Deinstallieren aus " + dir);
    if (!is_full_path(dir)) {
        err = L"The install folder is unknown. Remove re-silver under Apps and features.";
        return false;
    }
    const std::wstring exe = dir + L"\\" + kExeName;
    if (exists(exe) && !DeleteFileW(exe.c_str())) {
        err = L"Could not remove " + exe + L". Is re-silver still running? Close it and try again.";
        return false;
    }
    DeleteFileW((dir + L"\\" + kLauncherName).c_str());
    DeleteFileW((dir + L"\\silver.log").c_str());
    DeleteFileW((dir + L"\\LICENSE.txt").c_str());
    DeleteFileW((dir + L"\\NOTICE.txt").c_str());
    DeleteFileW((start_menu_dir() + L"\\" + kLinkName).c_str());
    RemoveDirectoryW(start_menu_dir().c_str());
    DeleteFileW(desktop_link().c_str());
    RegDeleteKeyW(HKEY_CURRENT_USER, kUninstallKey);
    const std::wstring setup = dir + L"\\" + kSetupName;
    if (lstrcmpiW(self_path().c_str(), setup.c_str()) == 0) {
        start_self_delete(setup, dir);
    } else {
        DeleteFileW(setup.c_str());
        RemoveDirectoryW(dir.c_str());
    }
    note(L"deinstalliert");
    return true;
}

std::wstring status_text(const GameCheck& c, const std::wstring& dir) {
    if (dir.empty()) return L"Choose the folder where Silver is installed.";
    switch (c.state) {
        case GameState::Missing:
            return L"No Silver installation in this folder (" + c.missing +
                   L" is missing). Choose the folder that contains silver.exe and the silver subfolder.";
        case GameState::Known:
            return L"Found Silver (" + c.version + L"). Ready to install.";
        case GameState::Unknown:
            return L"Silver found, but this version is unknown. re-silver is only tested with the German GOG release "
                   L"1.23 and may not work with it. If you try it, please report these values:\r\nsilver.exe " +
                   widen(c.exe_sha256.empty() ? "missing or not readable" : c.exe_sha256.c_str()) + L"\r\nglobal.eng " +
                   widen(c.text_sha256.c_str());
    }
    return L"";
}

std::wstring dialog_text(HWND dlg, int id) {
    wchar_t buf[MAX_PATH] = {};
    GetDlgItemTextW(dlg, id, buf, MAX_PATH);
    return trimmed(buf);
}

void refresh(HWND dlg) {
    const std::wstring dir = dialog_text(dlg, IDC_GAME);
    const GameCheck c = check_game_dir(dir);
    SetDlgItemTextW(dlg, IDC_STATUS, status_text(c, dir).c_str());
    EnableWindow(GetDlgItem(dlg, IDOK), c.state != GameState::Missing);
    EnableWindow(GetDlgItem(dlg, IDC_UNINSTALL), exists(registered_dir() + L"\\" + kExeName));
}

void browse(HWND dlg) {
    BROWSEINFOW bi = {};
    bi.hwndOwner = dlg;
    bi.lpszTitle = L"Choose the folder where Silver is installed";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return;
    wchar_t path[MAX_PATH];
    if (SHGetPathFromIDListW(pidl, path)) SetDlgItemTextW(dlg, IDC_GAME, path);
    CoTaskMemFree(pidl);
}

void browse_target(HWND dlg) {
    BROWSEINFOW bi = {};
    bi.hwndOwner = dlg;
    bi.lpszTitle = L"Choose the folder to install re-silver to";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return;
    wchar_t path[MAX_PATH];
    if (SHGetPathFromIDListW(pidl, path)) SetDlgItemTextW(dlg, IDC_DIR, path);
    CoTaskMemFree(pidl);
}

void on_install(HWND dlg) {
    const std::wstring game = dialog_text(dlg, IDC_GAME);
    const std::wstring target = dialog_text(dlg, IDC_DIR);
    const GameCheck c = check_game_dir(game);
    note(L"Prüfung " + game + L": silver.exe " + widen(c.exe_sha256.c_str()) + L", global.eng " +
         widen(c.text_sha256.c_str()));
    if (c.state == GameState::Missing) return;
    if (c.state == GameState::Unknown &&
        silver::quiet::message(
            dlg,
            L"This version of Silver is unknown to re-silver. It may not start or may show wrong texts.\n\n"
            L"Install anyway?",
            L"re-silver Setup", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
        return;
    std::wstring err;
    if (!install(game, target, IsDlgButtonChecked(dlg, IDC_DESKTOP) == BST_CHECKED, err)) {
        note(L"Fehler: " + err);
        silver::quiet::message(dlg, err.c_str(), L"re-silver Setup", MB_OK | MB_ICONERROR);
        return;
    }
    refresh(dlg);
    if (silver::quiet::message(dlg,
                               (L"re-silver " + widen(RESILVER_VERSION) +
                                L" is installed. Start it from the Start menu (re-silver)"
                                L" or the desktop shortcut.\n\nStart re-silver now?")
                                   .c_str(),
                               L"re-silver Setup", MB_YESNO | MB_ICONINFORMATION) == IDYES) {
        const std::wstring dir = registered_dir();
        ShellExecuteW(dlg, nullptr, (dir + L"\\" + kLauncherName).c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL);
        EndDialog(dlg, 0);
    }
}

void on_uninstall(HWND dlg) {
    if (silver::quiet::message(dlg,
                               (L"Remove re-silver? Your save games in " + registered_dir() +
                                L"\\saves are kept.\n\nSilver itself is not touched.")
                                   .c_str(),
                               L"re-silver Setup", MB_YESNO | MB_ICONQUESTION) != IDYES)
        return;
    std::wstring err;
    if (!uninstall(err)) {
        silver::quiet::message(dlg, err.c_str(), L"re-silver Setup", MB_OK | MB_ICONERROR);
        return;
    }
    silver::quiet::message(dlg, L"re-silver has been removed.", L"re-silver Setup", MB_OK | MB_ICONINFORMATION);
    EndDialog(dlg, 0);
}

INT_PTR CALLBACK dialog_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM) {
    switch (msg) {
        case WM_INITDIALOG: {
            SendMessageW(dlg, WM_SETICON, ICON_BIG,
                         reinterpret_cast<LPARAM>(LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1))));
            SetWindowTextW(dlg, (L"re-silver " + widen(RESILVER_VERSION) + L" Setup").c_str());
            std::wstring game = reg_get(L"SilverDir");
            if (game.empty()) game = find_gog_dir();
            SetDlgItemTextW(dlg, IDC_GAME, game.c_str());
            SetDlgItemTextW(dlg, IDC_DIR, registered_dir().c_str());
            CheckDlgButton(dlg, IDC_DESKTOP, BST_CHECKED);
            refresh(dlg);
            return TRUE;
        }
        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case IDC_GAME:
                    if (HIWORD(wp) == EN_CHANGE) refresh(dlg);
                    return TRUE;
                case IDC_BROWSE:
                    browse(dlg);
                    return TRUE;
                case IDC_DIRBROWSE:
                    browse_target(dlg);
                    return TRUE;
                case IDOK:
                    on_install(dlg);
                    return TRUE;
                case IDC_UNINSTALL:
                    on_uninstall(dlg);
                    return TRUE;
                case IDCANCEL:
                    EndDialog(dlg, 0);
                    return TRUE;
                default:
                    break;
            }
            break;
        default:
            break;
    }
    return FALSE;
}

// Kommandozeile des Setups.
struct QuietArgs {
    std::wstring game, target;  // /game, /dir
    bool desktop = false, force = false, remove = false;
};

int run_quiet(const QuietArgs& a) {
    std::wstring err;
    const std::wstring& game = a.game;
    if (a.remove) return uninstall(err) ? 0 : (note(L"Fehler: " + err), 1);
    const GameCheck c = check_game_dir(game);
    note(L"Prüfung " + game + L": " + status_text(c, game));
    if (c.state == GameState::Missing) return 3;
    if (c.state == GameState::Unknown && !a.force) return 2;
    if (!install(game, a.target.empty() ? registered_dir() : a.target, a.desktop, err))
        return (note(L"Fehler: " + err), 1);
    return 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int) {
    CoInitialize(nullptr);
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    QuietArgs args;
    for (int i = 1; i < argc; ++i) {
        const std::wstring a = argv[i];
        if (lstrcmpiW(a.c_str(), L"/S") == 0)
            g_quiet = true;
        else if (lstrcmpiW(a.c_str(), L"/uninstall") == 0)
            args.remove = true;
        else if (lstrcmpiW(a.c_str(), L"/desktop") == 0)
            args.desktop = true;
        else if (lstrcmpiW(a.c_str(), L"/force") == 0)
            args.force = true;
        else if (lstrcmpiW(a.c_str(), L"/game") == 0 && i + 1 < argc)
            args.game = trimmed(argv[++i]);
        else if (lstrcmpiW(a.c_str(), L"/dir") == 0 && i + 1 < argc)
            args.target = trimmed(argv[++i]);
    }
    LocalFree(static_cast<HLOCAL>(argv));
    silver::quiet::no_error_dialogs();
    note(L"re-silver-setup " + widen(RESILVER_VERSION) + L" gestartet");
    int rc = 0;
    if (g_quiet) {
        rc = run_quiet(args);
    } else if (args.remove) {
        HWND none = nullptr;
        on_uninstall(none);
    } else {
        silver::quiet::dialog(inst, MAKEINTRESOURCEW(IDD_SETUP), dialog_proc);
    }
    note(L"Ende, Code " + std::to_wstring(rc));
    CoUninitialize();
    return rc;
}
