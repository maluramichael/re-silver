// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
// Harte Speichergrenze (HANDBUCH.md Abschnitt 18): Job Object mit JOB_OBJECT_LIMIT_PROCESS_MEMORY, gilt auch für
// gestartete Kindprozesse. Darüber scheitert die Anforderung (bad_alloc), statt dass der Rechner auslagert, während
// jemand daran spielt (re-evermore: ein Testlauf belegte 105 GB, e34150c). Die Umgebungsvariable env_name ändert die
// Grenze in MB, 0 schaltet ab. Der Griff bleibt absichtlich offen, der Job lebt bis zum Prozessende.
// Läuft ab XP. Steckt der Prozess schon in einem Job ohne Verschachtelung (vor Windows 8), gibt es nur einen Hinweis.
// Wer die Grenze prüft (QueryInformationJobObject): Windows rundet auf ganze Seiten ab, also
// `got <= want && want - got < 4096`, nicht Gleichheit (gruntz 8095c16).
#pragma once
#include <windows.h>

#include <cstdio>
#include <cstdlib>

namespace re {

inline void limit_memory(const char* env_name, unsigned long long default_mb = 4096) {
    unsigned long long mb = default_mb;
    char value[32];
    const DWORD n = GetEnvironmentVariableA(env_name, value, sizeof(value));
    if (n > 0 && n < sizeof(value)) mb = std::strtoull(value, nullptr, 10);
    if (mb == 0) return;
    HANDLE job = CreateJobObjectA(nullptr, nullptr);
    if (!job) return;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info = {};
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_PROCESS_MEMORY;
    const unsigned long long bytes = mb * 1024 * 1024;  // 32-Bit: passt nicht immer in SIZE_T, dann Höchstwert
    info.ProcessMemoryLimit = bytes > static_cast<SIZE_T>(-1) ? static_cast<SIZE_T>(-1) : static_cast<SIZE_T>(bytes);
    if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof(info)) ||
        !AssignProcessToJobObject(job, GetCurrentProcess()))
        std::printf("Hinweis: Speichergrenze nicht gesetzt (Fehler %lu)\n", GetLastError());
}

}  // namespace re
