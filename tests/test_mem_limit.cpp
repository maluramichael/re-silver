// Das Testprogramm steckt in einem Job Object mit Speichergrenze (re/mem_limit.h, re-playbook Abschnitt 18).
#include <windows.h>

#include "check.h"

SILVER_TEST(test_memory_limit) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info = {};
    const bool ok =
        QueryInformationJobObject(nullptr, JobObjectExtendedLimitInformation, &info, sizeof(info), nullptr) != 0;
    silver::test::check(ok && (info.BasicLimitInformation.LimitFlags & JOB_OBJECT_LIMIT_PROCESS_MEMORY) != 0,
                        "Speichergrenze je Prozess gesetzt");
}
