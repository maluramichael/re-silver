// re/mem_limit.h für macOS: ohne Wirkung. Das Original (common/include/re/mem_limit.h) setzt ein Windows-Job-Object; macOS
// hat kein verlässliches Gegenstück (RLIMIT_AS wird nicht durchgesetzt). Gleiche Schnittstelle, damit der Spielcode gleich bleibt.
#pragma once

namespace re {

inline void limit_memory(const char*, unsigned long long = 4096) {}

}  // namespace re
