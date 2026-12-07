// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
//
// Die eine Zeitquelle (HANDBUCH.md Abschnitt 28): Die Logik zählt Ticks, Bild und Ton leiten ihre Zeit daraus ab und
// fragen nie selbst die Uhr. Wer eine eigene Position führt (Ton, Film, Animation), meldet sich mit on_jump an;
// Laden, Überspringen und Szenenwechsel gehen alle über jump(). Vorbild für den Fehler, den das verhindert: ein
// Tonausgang, der seinen Startpunkt beim ersten Bild merkt und nach dem Überspringen Minuten zu spät spielt.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace re {

// Warum gesprungen wird. Beim Szenenwechsel richtet sich der Ton neu aus (was die neue Szene schon gestartet hat,
// bleibt), nur beim Laden wird verworfen (re-stta: sonst ginge ein beim Anlegen gestarteter Dialog verloren).
enum class Jump { Scene, Load, Skip };

class Timeline {
public:
    using ListenerId = std::size_t;

    explicit Timeline(double hz, int max_catch_up = 4) : hz_(hz), max_catch_up_(max_catch_up) {}

    // Wie viele Logikschritte nach elapsed Sekunden echter Zeit fällig sind. Hängt die Schleife länger, wird nicht
    // alles nachgeholt. speed ist der Zeitraffer. Kopflos braucht man due() nicht: einfach step() in einer Schleife.
    int due(double elapsed, int speed = 1) {
        pending_ += elapsed * hz_;
        int n = static_cast<int>(std::floor(pending_ + 1e-6));
        if (n > max_catch_up_) {
            n = max_catch_up_;
            pending_ = 0;
        } else {
            pending_ -= n;
        }
        return n * speed;
    }

    // Sekunden echter Zeit bis zum nächsten fälligen Schritt (ohne Zeitraffer), zum Warten in der Hauptschleife.
    double until_next() const { return (1.0 - pending_) / hz_; }

    void step() { ++tick_; }
    std::uint64_t tick() const { return tick_; }
    double hz() const { return hz_; }
    double seconds() const { return static_cast<double>(tick_) / hz_; }

    // Wer kürzer lebt als die Zeitquelle, meldet sich wieder ab (JumpSubscription).
    ListenerId on_jump(std::function<void(const Timeline&)> listener) {
        listeners_.emplace_back(++last_id_, std::move(listener));
        return last_id_;
    }
    void remove_listener(ListenerId id) {
        for (std::size_t i = 0; i < listeners_.size(); ++i)
            if (listeners_[i].first == id) {
                listeners_.erase(listeners_.begin() + static_cast<std::ptrdiff_t>(i));
                return;
            }
    }
    Jump why() const { return why_; }  // Grund des letzten Sprungs

    // Laden, Überspringen, Szenenwechsel: neuer Stand, angesammelte Zeit verfällt, alle richten sich neu aus.
    // Führt das Spiel seinen eigenen Zähler (er springt mit jedem Spielstand), gibt es ihn hier herein.
    void jump(std::uint64_t tick, Jump why = Jump::Scene) {
        tick_ = tick;
        why_ = why;
        pending_ = 0;
        for (const auto& listener : listeners_) listener.second(*this);
    }

private:
    double hz_;
    double pending_ = 0;
    int max_catch_up_;
    std::uint64_t tick_ = 0;
    ListenerId last_id_ = 0;
    Jump why_ = Jump::Scene;
    std::vector<std::pair<ListenerId, std::function<void(const Timeline&)>>> listeners_;
};

// Anmeldung, die sich mit ihrem Besitzer abmeldet. Muss vor der Timeline enden.
class JumpSubscription {
public:
    JumpSubscription(Timeline& timeline, std::function<void(const Timeline&)> listener)
        : timeline_(timeline), id_(timeline.on_jump(std::move(listener))) {}
    ~JumpSubscription() { timeline_.remove_listener(id_); }
    JumpSubscription(const JumpSubscription&) = delete;
    JumpSubscription& operator=(const JumpSubscription&) = delete;

private:
    Timeline& timeline_;
    Timeline::ListenerId id_;
};

}  // namespace re
