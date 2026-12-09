// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
// <spiel>_test.exe [spielordner] [filter]: führt alle registrierten Fälle aus (optional nur Namen mit filter).
// Ohne Filter schreibt der Lauf test-results.json neben die Exe (Grundlage für tools/progress.py).
// Hängt ein Fall länger als <SPIEL>_TEST_TIMEOUT_S Sekunden (Vorgabe 1800, 0 aus), endet der Prozess mit 124.
// Der Prozess begrenzt zuerst seinen Speicher und läuft immer im Hintergrundmodus. Im Debug-Build (RE_CHECK=leak)
// läuft jeder Fall zweimal, und was beim zweiten Lauf liegen bleibt, ist ein Fehler.
// Projektangaben als Definitionen (CMake re_test_main): RE_TEST_NAME ("SACRED"), RE_TEST_DATA_FILE (Pflichtdatei
// relativ zum Spielordner), RE_TEST_DATA_DIR (Vorgabe ".local/game").
#include <windows.h>

#include <crtdbg.h>

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "re/leak_check.h"
#include "re/mem_limit.h"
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
    char buf[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    const std::string p(buf, n);
    const size_t cut = p.find_last_of("\\/");
    return cut == std::string::npos ? std::string(".") : p.substr(0, cut);
}

std::string results_path() {
    return exe_dir() + "\\test-results.json";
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

// CRT-Meldungen (assert, Iteratorprüfung, /RTC1, abort, Absturz) nach stderr statt in ein Fenster: ein Dialog hielte
// den unbeaufsichtigten Lauf an und käme in den Vordergrund (HANDBUCH.md Abschnitt 18; aus re-sacredgold).
void quiet_crt() {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#ifdef _DEBUG
    for (const int kind : {_CRT_ERROR, _CRT_ASSERT}) {
        _CrtSetReportMode(kind, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(kind, _CRTDBG_FILE_STDERR);
    }
#endif
}

// Zeitgrenze je Fall (aus re-nfsu; ein hängender Test hat dort einmal 9 Stunden blockiert). Die letzte Zeile
// "== <fall>" nennt den Schuldigen.
void CALLBACK time_up(void*, BOOLEAN) {
    std::fputs("FAIL Zeitgrenze überschritten\n", stdout);
    std::fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 124);
}

unsigned long timeout_ms() {
    char value[32];
    const DWORD n = GetEnvironmentVariableA(RE_TEST_NAME "_TEST_TIMEOUT_S", value, sizeof(value));
    const unsigned long seconds = n > 0 && n < sizeof(value) ? std::strtoul(value, nullptr, 10) : 1800;
    return seconds > 4000000 ? 4000000000UL : seconds * 1000;
}

bool exists(const char* path) {
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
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
    re::test::quiet_crt();
    re::limit_memory(RE_TEST_NAME "_TEST_MEM_MB");
    SetEnvironmentVariableA(RE_TEST_NAME "_BACKGROUND", "1");  // für Kindprozesse
    _putenv_s(RE_TEST_NAME "_BACKGROUND", "1");                // für getenv im eigenen Prozess
    // Eigener Temp-Ordner neben der Exe: Fälle legen unter %TEMP% Ordner mit festen Namen an und leeren sie vorher.
    // Zwei Testprogramme (Worktrees, normal und ASan) löschten sich so gegenseitig die Dateien (re-sacredgold).
    // Gilt auch für gestartete Programme. ponytail: zwei Läufe derselben Exe teilen sich den Ordner weiter.
    char exe[MAX_PATH];
    const DWORD exe_len = GetModuleFileNameA(nullptr, exe, MAX_PATH);
    if (exe_len && exe_len < MAX_PATH) {
        std::string temp(exe, exe_len);
        temp = temp.substr(0, temp.find_last_of('\\')) + "\\test-temp";
        if (CreateDirectoryA(temp.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS) {
            for (const char* var : {"TMP", "TEMP"}) {
                SetEnvironmentVariableA(var, temp.c_str());
                _putenv_s(var, temp.c_str());
            }
        }
    }
    using namespace re::test;
    const std::string game = argc > 1 ? argv[1] : RE_TEST_DATA_DIR;
    const std::string filter = argc > 2 ? argv[2] : "";
    const DWORD attr = GetFileAttributesA((game + "/" RE_TEST_DATA_FILE).c_str());
    const bool have_data = attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
    if (!have_data) std::printf("Keine Spieldaten in %s: Fälle mit Spieldaten werden übersprungen\n", game.c_str());
    // Vor einem vollen Lauf das alte Ergebnis löschen: nach einem Absturz darf kein alter Stand aufgezeichnet werden.
    if (filter.empty()) std::remove(results_path().c_str());
    std::vector<std::pair<std::string, bool>> cases;
    std::vector<std::string> skipped;
    const unsigned long limit = timeout_ms();
    for (const Entry& e : registry()) {
        if (!filter.empty() && std::string(e.name).find(filter) == std::string::npos) continue;
        if ((e.needs_data && !have_data) || (e.needs_path && !exists(e.needs_path))) {
            std::printf("== %s (übersprungen, braucht %s)\n", e.name, e.needs_path ? e.needs_path : "Spieldaten");
            skipped.emplace_back(e.name);
            continue;
        }
        std::printf("== %s\n", e.name);
        std::fflush(stdout);
        HANDLE timer = nullptr;
        if (limit) CreateTimerQueueTimer(&timer, nullptr, time_up, nullptr, limit, 0, WT_EXECUTEONLYONCE);
        const int before = g_failures;
        const long long leaked = re::leaked_bytes([&] { run_case(e, game); });
        if (leaked > 0) check(false, std::string(e.name) + ": Speicherleck, " + std::to_string(leaked) + " Byte");
        if (timer) DeleteTimerQueueTimer(nullptr, timer, nullptr);
        cases.emplace_back(e.name, g_failures == before);
    }
    // Ein Lauf, in dem nichts lief, ist kein grüner Lauf (Tippfehler im Filter, Fälle nicht gelinkt).
    if (cases.empty() && skipped.empty()) check(false, "kein Testfall lief");
    std::printf("%s (%d Fehler, %zu übersprungen)\n", g_failures ? "FEHLGESCHLAGEN" : "BESTANDEN", g_failures,
                skipped.size());
    if (filter.empty()) write_results(cases, skipped);
    return g_failures ? 1 : 0;
}
