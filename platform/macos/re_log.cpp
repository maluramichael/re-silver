// re/log.h für macOS: Logdatei plus stderr statt Debugger-Ausgabestrom (OutputDebugString gibt es nicht).
// Gegenstück zu common/src/log.cpp.
#include <cstdarg>
#include <cstdio>

#include "re/log.h"

namespace re {
namespace {
FILE* g_log = nullptr;
}

void log_open(const std::string& path) {
    if (g_log) std::fclose(g_log);
    g_log = std::fopen(path.c_str(), "w");
}

void log_line(const char* fmt, ...) {
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    std::fprintf(stderr, "%s\n", buf);
    if (g_log) {
        std::fprintf(g_log, "%s\n", buf);
        std::fflush(g_log);
    }
}

}  // namespace re
