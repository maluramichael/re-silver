#include "self_delete.h"

#include <windows.h>

#include <vector>

namespace silver::setup {

bool start_self_delete(const std::wstring& file, const std::wstring& dir) {
    std::wstring cmd = L"cmd.exe /c for /l %i in (1,1,600) do (ping -n 2 127.0.0.1 >nul & del /f /q \"" + file +
                       L"\" >nul 2>&1 & if not exist \"" + file + L"\" (rd \"" + dir + L"\" >nul 2>&1 & exit))";
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    std::vector<wchar_t> line(cmd.begin(), cmd.end());
    line.push_back(0);
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}

}  // namespace silver::setup
