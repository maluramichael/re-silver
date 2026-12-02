#pragma once
#include <string>

namespace silver {

// Schreibt nach silver.log neben der Exe und in den Debugger-Ausgabestrom.
void log_open(const std::string& path);
void log_line(const char* fmt, ...);

}  // namespace silver
