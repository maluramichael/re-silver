// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
#pragma once
#include <string>

namespace re {

// Schreibt in die Logdatei (log_open) und in den Debugger-Ausgabestrom.
void log_open(const std::string& path);
void log_line(const char* fmt, ...);

}  // namespace re
