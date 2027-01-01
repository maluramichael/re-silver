#ifdef _WIN32
#include "start_options.h"

#include "platform/os.h"

namespace silver {

void write_cli_line(const std::string& line, bool error) {
    // WinMain may have no CRT stream even when the parent supplied a redirected standard handle.
    const HANDLE out = GetStdHandle(error ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    if (out == nullptr || out == INVALID_HANDLE_VALUE) return;
    const std::string record = line + '\n';
    DWORD written = 0;
    WriteFile(out, record.data(), static_cast<DWORD>(record.size()), &written, nullptr);
}

}  // namespace silver
#endif
