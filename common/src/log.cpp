// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
#include <windows.h>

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
    OutputDebugStringA(buf);
    OutputDebugStringA("\n");
    if (g_log) {
        std::fprintf(g_log, "%s\n", buf);
        std::fflush(g_log);
    }
}

}  // namespace re
