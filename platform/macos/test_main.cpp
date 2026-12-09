// Testrahmen für macOS (Gegenstück zu common/src/test_main.cpp, re_test_main in platform/macos/CMakeLists.txt).
// <spiel>_test [spielordner] [filter]: führt alle registrierten Fälle aus (optional nur Namen mit filter). Ohne Filter
// schreibt der Lauf test-results.json neben die Datei. Hängt ein Fall länger als <SPIEL>_TEST_TIMEOUT_S Sekunden
// (Vorgabe 1800, 0 aus), endet der Prozess mit 124. Läuft immer im Hintergrundmodus. Ohne Job-Object-Speichergrenze
// (macOS kennt kein verlässliches RLIMIT_AS) und ohne Fehlerdialoge der Windows-CRT.
#include <mach-o/dyld.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <map>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "re/leak_check.h"
#include "re/test.h"

#if !defined(RE_TEST_NAME) || !defined(RE_TEST_DATA_FILE)
#error "RE_TEST_NAME und RE_TEST_DATA_FILE fehlen (CMake: re_test_main)"
#endif
#ifndef RE_TEST_DATA_DIR
#define RE_TEST_DATA_DIR ".local/game"
#endif

namespace re::test {
namespace {
int g_failures = 0;
std::map<std::string, std::pair<long long, long long>> g_progress;

std::string json_escape(const std::string& s) {
    std::string o;
    for (const char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (static_cast<unsigned char>(c) < 0x20) continue;
        o += c;
    }
    return o;
}

std::string exe_dir() {
    char buf[PATH_MAX] = {};
    uint32_t n = sizeof(buf);
    if (_NSGetExecutablePath(buf, &n) != 0) return ".";
    const std::string p(buf);
    const size_t cut = p.find_last_of('/');
    return cut == std::string::npos ? std::string(".") : p.substr(0, cut);
}

std::string results_path() {
    return exe_dir() + "/test-results.json";
}

void write_results(const std::vector<std::pair<std::string, bool>>& cases, const std::vector<std::string>& skipped) {
    const std::string path = results_path();
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "{\n  \"failures\": %d,\n  \"cases\": {", g_failures);
    for (size_t i = 0; i < cases.size(); ++i)
        std::fprintf(f, "%s\n    \"%s\": %s", i ? "," : "", json_escape(cases[i].first).c_str(),
                     cases[i].second ? "true" : "false");
    std::fprintf(f, "\n  },\n  \"skipped\": [");
    for (size_t i = 0; i < skipped.size(); ++i)
        std::fprintf(f, "%s\n    \"%s\"", i ? "," : "", json_escape(skipped[i]).c_str());
    std::fprintf(f, "\n  ],\n  \"progress\": {");
    size_t i = 0;
    for (const auto& kv : g_progress)
        std::fprintf(f, "%s\n    \"%s\": [%lld, %lld]", i++ ? "," : "", json_escape(kv.first).c_str(), kv.second.first,
                     kv.second.second);
    std::fprintf(f, "\n  }\n}\n");
    std::fclose(f);
    std::printf("Ergebnisse: %s\n", path.c_str());
}

// Zeitgrenze je Fall (aus re-nfsu; ein hängender Test hat dort einmal 9 Stunden blockiert). Die letzte Zeile
// "== <fall>" nennt den Schuldigen. Ein Wächterfaden beendet den Prozess, wenn der Fall nicht fertig wird.
class Watchdog {
public:
    explicit Watchdog(unsigned long seconds) {
        if (!seconds) return;
        thread_ = std::thread([this, seconds] {
            const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
            while (!done_) {
                if (std::chrono::steady_clock::now() >= end) {
                    std::fputs("FAIL Zeitgrenze überschritten\n", stdout);
                    std::fflush(stdout);
                    _exit(124);
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
        });
    }
    ~Watchdog() {
        done_ = true;
        if (thread_.joinable()) thread_.join();
    }
    Watchdog(const Watchdog&) = delete;
    Watchdog& operator=(const Watchdog&) = delete;

private:
    std::atomic<bool> done_{false};
    std::thread thread_;
};

unsigned long timeout_seconds() {
    const char* v = std::getenv(RE_TEST_NAME "_TEST_TIMEOUT_S");
    return v && *v ? std::strtoul(v, nullptr, 10) : 1800;
}

bool exists(const char* path) {
    struct stat st;
    return ::stat(path, &st) == 0;
}

bool is_file(const std::string& path) {
    struct stat st;
    return ::stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

void run_case(const Entry& e, const std::string& game) {
    try {
        e.fn(game);
    } catch (const std::exception& ex) {
        check(false, std::string(e.name) + ": Ausnahme: " + ex.what());
    }
}

}  // namespace

void check(bool ok, const std::string& what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++g_failures;
}

void progress(const std::string& key, long long done, long long total) {
    g_progress[key] = {done, total};
    std::printf("     Fortschritt %s: %lld von %lld\n", key.c_str(), done, total);
}

}  // namespace re::test

int main(int argc, char** argv) {
    ::setenv(RE_TEST_NAME "_BACKGROUND", "1", 1);
    // Eigener Temp-Ordner neben der Datei: zwei Testprogramme (Worktrees) löschten sich sonst gegenseitig die Dateien.
    const std::string temp = re::test::exe_dir() + "/test-temp";
    if (::mkdir(temp.c_str(), 0777) == 0 || errno == EEXIST) ::setenv("TMPDIR", temp.c_str(), 1);
    using namespace re::test;
    const std::string game = argc > 1 ? argv[1] : RE_TEST_DATA_DIR;
    const std::string filter = argc > 2 ? argv[2] : "";
    const bool have_data = is_file(game + "/" RE_TEST_DATA_FILE);
    if (!have_data) std::printf("Keine Spieldaten in %s: Fälle mit Spieldaten werden übersprungen\n", game.c_str());
    // Vor einem vollen Lauf das alte Ergebnis löschen: nach einem Absturz darf kein alter Stand aufgezeichnet werden.
    if (filter.empty()) std::remove(results_path().c_str());
    std::vector<std::pair<std::string, bool>> cases;
    std::vector<std::string> skipped;
    const unsigned long limit = timeout_seconds();
    for (const Entry& e : registry()) {
        if (!filter.empty() && std::string(e.name).find(filter) == std::string::npos) continue;
        if ((e.needs_data && !have_data) || (e.needs_path && !exists(e.needs_path))) {
            std::printf("== %s (übersprungen, braucht %s)\n", e.name, e.needs_path ? e.needs_path : "Spieldaten");
            skipped.emplace_back(e.name);
            continue;
        }
        std::printf("== %s\n", e.name);
        std::fflush(stdout);
        const int before = g_failures;
        {
            Watchdog watchdog(limit);
            const long long leaked = re::leaked_bytes([&] { run_case(e, game); });
            if (leaked > 0) check(false, std::string(e.name) + ": Speicherleck, " + std::to_string(leaked) + " Byte");
        }
        cases.emplace_back(e.name, g_failures == before);
    }
    // Ein Lauf, in dem nichts lief, ist kein grüner Lauf (Tippfehler im Filter, Fälle nicht gelinkt).
    if (cases.empty() && skipped.empty()) check(false, "kein Testfall lief");
    std::printf("%s (%d Fehler, %zu übersprungen)\n", g_failures ? "FEHLGESCHLAGEN" : "BESTANDEN", g_failures,
                skipped.size());
    if (filter.empty()) write_results(cases, skipped);
    return g_failures ? 1 : 0;
}
