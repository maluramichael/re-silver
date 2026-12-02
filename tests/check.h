#pragma once
// Minimaler Testrahmen: Jede tests/test_*.cpp registriert Fälle mit SILVER_TEST(name) { ... }
// und prüft mit check(bedingung, text). Fälle bekommen das Spielverzeichnis als Argument.
#include <string>
#include <vector>

namespace silver::test {

using TestFn = void (*)(const std::string& game_dir);

struct Registry {
    struct Entry {
        const char* name;
        TestFn fn;
    };
    static std::vector<Entry>& all() {
        static std::vector<Entry> entries;
        return entries;
    }
};

struct Registrar {
    Registrar(const char* name, TestFn fn) { Registry::all().push_back({name, fn}); }
};

void check(bool ok, const std::string& what);

}  // namespace silver::test

#define SILVER_TEST(name)                                                         \
    static void name(const std::string& game_dir);                               \
    static ::silver::test::Registrar name##_registrar(#name, &name);             \
    static void name([[maybe_unused]] const std::string& game_dir)
