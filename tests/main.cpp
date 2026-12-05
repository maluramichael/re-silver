// silver_test.exe <spielverzeichnis> [filter]: führt alle registrierten Fälle aus (optional nur Namen mit filter).
// Fälle mit SILVER_TEST_DATA brauchen Spieldaten und werden ohne <spielverzeichnis>/fixed.pal übersprungen.
#include <cstdio>
#include <exception>
#include <string>

#include "check.h"

namespace silver::test {
namespace {
int g_failures = 0;
}

void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++g_failures;
}

}  // namespace silver::test

int main(int argc, char** argv) {
    using namespace silver::test;
    const std::string game = argc > 1 ? argv[1] : ".";
    const std::string filter = argc > 2 ? argv[2] : "";
    // Spieldaten da? Ohne werden SILVER_TEST_DATA-Fälle übersprungen (GitHub-Runner, leerer Ordner).
    FILE* probe = std::fopen((game + "/fixed.pal").c_str(), "rb");
    const bool has_data = probe != nullptr;
    if (probe) std::fclose(probe);
    int skipped = 0;
    for (const Registry::Entry& e : Registry::all()) {
        if (!filter.empty() && std::string(e.name).find(filter) == std::string::npos) continue;
        if (e.needs_data && !has_data) {
            std::printf("skip %s (keine Spieldaten)\n", e.name);
            ++skipped;
            continue;
        }
        std::printf("== %s\n", e.name);
        try {
            e.fn(game);
        } catch (const std::exception& ex) {
            check(false, std::string(e.name) + ": Ausnahme: " + ex.what());
        }
    }
    std::printf("%s (%d Fehler, %d übersprungen)\n", g_failures ? "FEHLGESCHLAGEN" : "BESTANDEN", g_failures, skipped);
    return g_failures ? 1 : 0;
}
