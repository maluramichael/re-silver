// Harte Speichergrenze für das Testprogramm (HANDBUCH.md Abschnitt 18): Job Object mit
// JOB_OBJECT_LIMIT_PROCESS_MEMORY, gilt auch für gestartete Kindprozesse (Engine, Launcher). Vorgabe 4 GB je Prozess,
// änderbar über SILVER_TEST_MEM_MB (0 schaltet ab). Darüber scheitert die Anforderung (bad_alloc), statt dass der
// Rechner auslagert, während der Autor spielt (re-evermore: ein Testlauf belegte 105 GB, e34150c).
// Aufruf als erste Zeile von main() im Testprogramm. Der Griff bleibt absichtlich offen, der Job lebt bis zum Ende.
// Läuft ab XP. Steckt der Prozess schon in einem Job, der keine Verschachtelung erlaubt (vor Windows 8), scheitert
// AssignProcessToJobObject; dann gibt es nur einen Hinweis.
// Ein Test der Grenze (QueryInformationJobObject) vergleicht mit einer Seite Toleranz: Windows rundet ProcessMemoryLimit
// auf ganze Seiten ab, im 32-Bit-Build wird 0xFFFFFFFF zu 0xFFFFF000 (4095 MB). Also `got <= want && want - got < 4096`,
// nicht `got == want` (gruntz 8095c16, scheiterte in der CI).
// Vorlage: re-playbook/templates/tests/mem_limit.h.
#pragma once
#include <windows.h>
#include <cstdio>
#include <cstdlib>

inline void limit_test_memory() {
    unsigned long long mb = 4096;
    char value[32];
    const DWORD n = GetEnvironmentVariableA("SILVER_TEST_MEM_MB", value, sizeof(value));
    if (n > 0 && n < sizeof(value)) mb = std::strtoull(value, nullptr, 10);
    if (mb == 0) return;
    HANDLE job = CreateJobObjectA(nullptr, nullptr);
    if (!job) return;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info = {};
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_PROCESS_MEMORY;
    const unsigned long long bytes = mb * 1024 * 1024;  // 32-Bit-Build: 4096 MB passt nicht in SIZE_T, dann Höchstwert
    info.ProcessMemoryLimit = bytes > static_cast<SIZE_T>(-1) ? static_cast<SIZE_T>(-1) : static_cast<SIZE_T>(bytes);
    if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof(info)) ||
        !AssignProcessToJobObject(job, GetCurrentProcess()))
        std::printf("Hinweis: Speichergrenze nicht gesetzt (Fehler %lu)\n", GetLastError());
}
