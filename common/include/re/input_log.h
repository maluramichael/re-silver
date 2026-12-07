// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
//
// Aufzeichnung der Eingaben je Logiktick (HANDBUCH.md Abschnitt 29): Ein Schnappschuss ist der Weg dorthin, nicht der
// Speicherabzug. Kopf mit allem, was zum Wiederholen nötig ist (Start, Saat, Hash der Spieldaten, Hz, logische
// Auflösung), danach die Eingabe jedes Ticks als Lauflängen. Was eine Eingabe ist (Pad-Bits, Befehle), bestimmt das
// Spiel: eine Zeile ohne Zeilenumbruch, leer heißt "nichts".
//
//   re-input 1
//   hz=60
//   start=room 12
//   --
//   120
//   3 up a
//
// Werte aus dem Kopf sind fremde Eingaben: nie ungeprüft als Pfad verwenden.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace re {

class InputLog {
public:
    static constexpr std::uint64_t kMaxTicks = 10'000'000;  // gut 46 Stunden bei 60 Hz

    std::map<std::string, std::string> header;

    void push(const std::string& input) {
        if (!runs_.empty() && runs_.back().second == input)
            ++runs_.back().first;
        else
            runs_.emplace_back(1, input);
        ++ticks_;
    }

    std::uint64_t ticks() const { return ticks_; }
    const std::vector<std::pair<std::uint64_t, std::string>>& runs() const { return runs_; }

    // Eingabe des Ticks, leer hinter dem Ende. Zum Wiederholen am Stück besser über runs() laufen.
    std::string at(std::uint64_t tick) const {
        for (const auto& run : runs_) {
            if (tick < run.first) return run.second;
            tick -= run.first;
        }
        return {};
    }

    std::string save() const {
        std::string out = "re-input 1\n";
        for (const auto& kv : header) out += kv.first + "=" + kv.second + "\n";
        out += "--\n";
        for (const auto& run : runs_)
            out += std::to_string(run.first) + (run.second.empty() ? "" : " " + run.second) + "\n";
        return out;
    }

    // false bei fremdem Format, kaputter Zeile oder mehr als kMaxTicks; out ist dann unverändert.
    static bool parse(const std::string& text, InputLog& out) {
        InputLog log;
        std::size_t pos = 0;
        bool body = false;
        for (int number = 0; pos < text.size(); ++number) {
            std::size_t end = text.find('\n', pos);
            if (end == std::string::npos) end = text.size();
            std::string line = text.substr(pos, end - pos);
            pos = end + 1;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (number == 0) {
                if (line != "re-input 1") return false;
            } else if (!body) {
                const std::size_t eq = line.find('=');
                if (line == "--")
                    body = true;
                else if (eq == std::string::npos || eq == 0)
                    return false;
                else
                    log.header[line.substr(0, eq)] = line.substr(eq + 1);
            } else {
                if (line.empty() || line[0] < '0' || line[0] > '9') return false;
                char* rest = nullptr;
                const std::uint64_t count = std::strtoull(line.c_str(), &rest, 10);
                if (count == 0 || count > kMaxTicks - log.ticks_ || (*rest != '\0' && *rest != ' ')) return false;
                log.runs_.emplace_back(count, *rest == ' ' ? std::string(rest + 1) : std::string());
                log.ticks_ += count;
            }
        }
        if (!body) return false;
        out = std::move(log);
        return true;
    }

private:
    std::vector<std::pair<std::uint64_t, std::string>> runs_;
    std::uint64_t ticks_ = 0;
};

}  // namespace re
