#pragma once
// Minimaler Testrahmen: Jede tests/test_*.cpp registriert Fälle mit SILVER_TEST(name) { ... }
// und prüft mit check(bedingung, text). Fälle bekommen das Spielverzeichnis als Argument.
// SILVER_TEST_DATA(name): Fall braucht Spieldaten. Fehlt <spielverzeichnis>/fixed.pal (GitHub-Runner, leerer
// Ordner), wird er übersprungen und gemeldet; alle anderen müssen bestehen (re-playbook Abschnitt 13).
#include <string>
#include <vector>

namespace silver::test {

using TestFn = void (*)(const std::string& game_dir);

struct Registry {
    struct Entry {
        const char* name;
        TestFn fn;
        bool needs_data;
    };
    static std::vector<Entry>& all() {
        static std::vector<Entry> entries;
        return entries;
    }
};

struct Registrar {
    Registrar(const char* name, TestFn fn, bool needs_data) { Registry::all().push_back({name, fn, needs_data}); }
};

void check(bool ok, const std::string& what);

}  // namespace silver::test

#define SILVER_TEST_IMPL(name, needs_data)                                        \
    static void name(const std::string& game_dir);                               \
    static ::silver::test::Registrar name##_registrar(#name, &name, needs_data); \
    static void name([[maybe_unused]] const std::string& game_dir)
#define SILVER_TEST(name) SILVER_TEST_IMPL(name, false)
#define SILVER_TEST_DATA(name) SILVER_TEST_IMPL(name, true)
