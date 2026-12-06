// silver_test.exe <spielverzeichnis> [filter]: führt alle registrierten Fälle aus (optional nur Namen mit filter).
// Fälle mit SILVER_TEST_DATA brauchen Spieldaten und werden ohne <spielverzeichnis>/fixed.pal übersprungen.
// Ohne Filter schreibt der Lauf test-results.json neben die Exe (Ergebnis je Fall, Grundlage von tools/progress.py,
// re-playbook Abschnitt 16): {"failures": n, "cases": {name: bool}, "skipped": [...], "progress": {}}.
#include <windows.h>

#include <cstdio>
#include <exception>
#include <string>
#include <utility>
#include <vector>

#include "check.h"
#include "mem_limit.h"

namespace silver::test {
namespace {
int g_failures = 0;

std::string exe_dir() {
    char buf[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    const std::string p(buf, n);
    const size_t cut = p.find_last_of("\\/");
    return cut == std::string::npos ? std::string(".") : p.substr(0, cut);
}

std::string json_escape(const std::string& s) {
    std::string r;
    for (char c : s) {
        if (c == '"' || c == '\\') r += '\\';
        r += c;
    }
    return r;
}

void write_results(const std::vector<std::pair<std::string, bool>>& cases, const std::vector<std::string>& skipped) {
    const std::string path = exe_dir() + "\\test-results.json";
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "{\n  \"failures\": %d,\n  \"cases\": {", g_failures);
    for (size_t i = 0; i < cases.size(); ++i)
        std::fprintf(f, "%s\n    \"%s\": %s", i ? "," : "", json_escape(cases[i].first).c_str(),
                     cases[i].second ? "true" : "false");
    std::fprintf(f, "\n  },\n  \"skipped\": [");
    for (size_t i = 0; i < skipped.size(); ++i)
        std::fprintf(f, "%s\n    \"%s\"", i ? "," : "", json_escape(skipped[i]).c_str());
    std::fprintf(f, "\n  ],\n  \"progress\": {}\n}\n");
    std::fclose(f);
    std::printf("Ergebnisse: %s\n", path.c_str());
}

}  // namespace

void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++g_failures;
}

}  // namespace silver::test

int main(int argc, char** argv) {
    limit_test_memory();  // erste Zeile: harte Speichergrenze, auch für Kindprozesse (re-playbook Abschnitt 18)
    using namespace silver::test;
    const std::string game = argc > 1 ? argv[1] : ".";
    const std::string filter = argc > 2 ? argv[2] : "";
    // Spieldaten da? Ohne werden SILVER_TEST_DATA-Fälle übersprungen (GitHub-Runner, leerer Ordner).
    FILE* probe = std::fopen((game + "/fixed.pal").c_str(), "rb");
    const bool has_data = probe != nullptr;
    if (probe) std::fclose(probe);
    std::vector<std::pair<std::string, bool>> cases;
    std::vector<std::string> skipped;
    for (const Registry::Entry& e : Registry::all()) {
        if (!filter.empty() && std::string(e.name).find(filter) == std::string::npos) continue;
        if (e.needs_data && !has_data) {
            std::printf("skip %s (keine Spieldaten)\n", e.name);
            skipped.push_back(e.name);
            continue;
        }
        std::printf("== %s\n", e.name);
        const int before = g_failures;
        try {
            e.fn(game);
        } catch (const std::exception& ex) {
            check(false, std::string(e.name) + ": Ausnahme: " + ex.what());
        }
        cases.emplace_back(e.name, g_failures == before);
    }
    if (filter.empty()) write_results(cases, skipped);
    std::printf("%s (%d Fehler, %d übersprungen)\n", g_failures ? "FEHLGESCHLAGEN" : "BESTANDEN", g_failures,
                int(skipped.size()));
    return g_failures ? 1 : 0;
}
