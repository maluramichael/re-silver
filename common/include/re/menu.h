// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
// Internes Menü aller Spiele-Nachbauten (re-playbook HANDBUCH.md Abschnitt 37). Aufbau, Navigation und Werte als
// Daten, Speichern über eine Ini-Schnittstelle des Spiels, Zeichnen nur über Rückrufe (Rechteck, Text) in virtuellen
// Pixeln mit einem Maßstab. Keine Spiellogik, keine Fensterfunktionen: jedes Spiel liefert seine Einträge,
// Beschriftungen (Sprache), Tastennamen und die Ini.
#pragma once
#include <algorithm>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace re::menu {

enum class Kind { Toggle, Choice, Number, Key, Action };

// Eine Zeile. id ist zugleich der Schlüssel für die Beschriftung (Hooks::label). Ohne section wird nichts gespeichert.
struct Entry {
    const char* id;
    const char* tab;
    Kind kind;
    const char* section = nullptr;
    const char* key = nullptr;
    int def = 0;                         // Vorgabe: Toggle 0/1, Choice Index, Number Wert, Key Tastencode
    int min = 0;                         // Number
    int max = 1;                         // Number; Choice: Zahl der Namen minus eins
    int step = 1;                        // Number
    const char* const* names = nullptr;  // Choice: Namen wie in der Ini, zugleich Beschriftungsschlüssel
    bool developer = false;              // nur sichtbar, wenn die Entwicklerreiter frei sind (set_developer)
};

// Ini des Spiels. Unbekannte Schlüssel müssen beim Schreiben erhalten bleiben (HANDBUCH.md Abschnitt 10).
struct Store {
    std::function<std::optional<std::string>(const char* section, const char* key)> read;
    std::function<void(const char* section, const char* key, const std::string& value)> write;
};

struct Hooks {
    std::function<std::string(std::string_view id)> label;  // Sprache; leer: id selbst
    std::function<std::string(int vk)> key_name;            // Tastencode zu Name; leer: Zahl
    std::function<int(std::string_view name)> key_code;     // Name zu Tastencode, -1 unbekannt
    std::function<void(const char* id)> act;                // Action-Zeile ausgelöst
};

struct Canvas {
    std::function<void(int x, int y, int w, int h, std::uint32_t argb)> fill;
    std::function<void(int x, int y, const std::string& text, std::uint32_t argb)> text;
    std::function<int(const std::string& text)> text_width;
    int char_h = 8;  // Zeilenhöhe der Schrift in virtuellen Pixeln
};

enum class Nav { Up, Down, Left, Right, PrevTab, NextTab, Activate, Back };

class Menu {
public:
    Menu(std::vector<Entry> entries, Hooks hooks) : entries_(std::move(entries)), hooks_(std::move(hooks)) {
        for (const Entry& e : entries_) values_.push_back(e.def);
    }

    // Im Hintergrundmodus und im Autopiloten false (HANDBUCH.md Abschnitte 18, 30): das Menü öffnet dann nie.
    void set_allowed(bool on) {
        allowed_ = on;
        if (!on) open_ = capturing_ = false;
    }
    void set_developer(bool on) {
        developer_ = on;
        clamp();
    }

    bool is_open() const { return open_; }
    void open() { open_ = allowed_; }
    void close() { open_ = capturing_ = false; }
    void toggle() { open_ ? close() : open(); }
    bool capturing() const { return capturing_; }

    int value(const char* id) const {
        const int i = find(id);
        return i < 0 ? 0 : values_[static_cast<std::size_t>(i)];
    }
    void set(const char* id, int v) {
        if (const int i = find(id); i >= 0)
            values_[static_cast<std::size_t>(i)] = fit(entries_[static_cast<std::size_t>(i)], v);
    }

    std::vector<std::string> tabs() const {
        std::vector<std::string> t;
        for (const Entry& e : entries_)
            if (visible(e) && std::find(t.begin(), t.end(), e.tab) == t.end()) t.push_back(e.tab);
        return t;
    }
    std::vector<const Entry*> rows() const {
        std::vector<const Entry*> r;
        const std::vector<std::string> t = tabs();
        if (t.empty()) return r;
        for (const Entry& e : entries_)
            if (visible(e) && t[tab_] == e.tab) r.push_back(&e);
        return r;
    }
    int tab() const { return tab_; }
    int row() const { return row_; }

    void nav(Nav n) {
        if (!open_ || capturing_) {
            if (capturing_ && n == Nav::Back) capturing_ = false;
            return;
        }
        const std::vector<const Entry*> r = rows();
        const int count = static_cast<int>(r.size());
        const int tab_count = static_cast<int>(tabs().size());
        switch (n) {
            case Nav::Up:
                row_ = count ? (row_ + count - 1) % count : 0;
                break;
            case Nav::Down:
                row_ = count ? (row_ + 1) % count : 0;
                break;
            case Nav::PrevTab:
                tab_ = tab_count ? (tab_ + tab_count - 1) % tab_count : 0, row_ = 0;
                break;
            case Nav::NextTab:
                tab_ = tab_count ? (tab_ + 1) % tab_count : 0, row_ = 0;
                break;
            case Nav::Back:
                close();
                break;
            case Nav::Left:
                step(r, -1);
                break;
            case Nav::Right:
                step(r, +1);
                break;
            case Nav::Activate:
                step(r, +1, true);
                break;
        }
    }

    // Nächste Taste nach Activate auf einer Key-Zeile; true, wenn sie verbraucht wurde.
    bool capture(int vk) {
        if (!capturing_) return false;
        capturing_ = false;
        const std::vector<const Entry*> r = rows();
        if (row_ < static_cast<int>(r.size())) set(r[static_cast<std::size_t>(row_)]->id, vk);
        return true;
    }

    // Werte aus der Ini; fehlende oder ungültige Werte gelten als Vorgabe.
    void load(const Store& s) {
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            const Entry& e = entries_[i];
            if (!e.section || !e.key) continue;
            const std::optional<std::string> v = s.read(e.section, e.key);
            values_[i] = v ? parse(e, *v) : e.def;
        }
    }
    void save(const Store& s) const {
        for (std::size_t i = 0; i < entries_.size(); ++i)
            if (entries_[i].section && entries_[i].key)
                s.write(entries_[i].section, entries_[i].key, text(entries_[i], values_[i]));
    }

    // Anzeige des Wertes einer Zeile (Beschriftung über Hooks::label).
    std::string shown(const Entry& e) const {
        const int v = values_[static_cast<std::size_t>(&e - entries_.data())];
        switch (e.kind) {
            case Kind::Toggle:
                return label(v ? "on" : "off");
            case Kind::Choice:
                return e.names ? label(e.names[std::clamp(v, 0, e.max)]) : std::to_string(v);
            case Kind::Number:
                return std::to_string(v);
            case Kind::Key:
                return capturing_ && &e == rows()[static_cast<std::size_t>(row_)] ? "..." : key_name(v);
            case Kind::Action:
                return {};
        }
        return {};
    }

    // Fenster in der Mitte der w x h großen Fläche; scale vergrößert Maße und Abstände, die Schrift bestimmt das Spiel.
    void draw(const Canvas& c, int w, int h, int scale = 1) const {
        if (!open_) return;
        const std::vector<std::string> t = tabs();
        const std::vector<const Entry*> r = rows();
        const int line = (c.char_h + 2) * scale;
        const int pad = 4 * scale;
        const int pw = std::min(w, 160 * scale), ph = std::min(h, line * (static_cast<int>(r.size()) + 2) + pad * 2);
        const int x = (w - pw) / 2, y = (h - ph) / 2;
        c.fill(x, y, pw, ph, 0xE0101018u);
        int tx = x + pad;
        for (std::size_t i = 0; i < t.size(); ++i) {
            const std::string name = label(t[i]);
            c.text(tx, y + pad, name, static_cast<int>(i) == tab_ ? 0xFFFFFFFFu : 0xFF808080u);
            tx += c.text_width(name) + pad;
        }
        for (std::size_t i = 0; i < r.size(); ++i) {
            const int ry = y + pad + line * (static_cast<int>(i) + 2);
            const std::uint32_t color = static_cast<int>(i) == row_ ? 0xFFFFFF60u : 0xFFC0C0C0u;
            c.text(x + pad, ry, label(r[i]->id), color);
            const std::string v = shown(*r[i]);
            c.text(x + pw - pad - c.text_width(v), ry, v, color);
        }
    }

private:
    std::vector<Entry> entries_;
    Hooks hooks_;
    std::vector<int> values_;
    bool allowed_ = true, open_ = false, developer_ = false, capturing_ = false;
    int tab_ = 0, row_ = 0;

    bool visible(const Entry& e) const { return developer_ || !e.developer; }
    int find(const char* id) const {
        for (std::size_t i = 0; i < entries_.size(); ++i)
            if (std::string_view(entries_[i].id) == id) return static_cast<int>(i);
        return -1;
    }
    std::string label(std::string_view id) const { return hooks_.label ? hooks_.label(id) : std::string(id); }
    std::string key_name(int vk) const { return hooks_.key_name ? hooks_.key_name(vk) : std::to_string(vk); }
    void clamp() {
        tab_ = std::min(tab_, std::max(0, static_cast<int>(tabs().size()) - 1));
        row_ = std::min(row_, std::max(0, static_cast<int>(rows().size()) - 1));
    }
    static int fit(const Entry& e, int v) {
        switch (e.kind) {
            case Kind::Toggle:
                return v ? 1 : 0;
            case Kind::Choice:
                return std::clamp(v, 0, e.max);
            case Kind::Number:
                return std::clamp(v, e.min, e.max);
            default:
                return v;
        }
    }
    void step(const std::vector<const Entry*>& r, int dir, bool activate = false) {
        if (row_ >= static_cast<int>(r.size())) return;
        const Entry& e = *r[static_cast<std::size_t>(row_)];
        if (e.kind == Kind::Action) {
            if (activate && hooks_.act) hooks_.act(e.id);
        } else if (e.kind == Kind::Key) {
            capturing_ = activate;
        } else if (e.kind == Kind::Toggle) {
            set(e.id, value(e.id) ? 0 : 1);
        } else if (e.kind == Kind::Choice) {  // ringsum
            set(e.id, (value(e.id) + dir + e.max + 1) % (e.max + 1));
        } else {
            set(e.id, value(e.id) + dir * e.step);
        }
    }
    int parse(const Entry& e, const std::string& s) const {
        if (e.kind == Kind::Choice && e.names) {
            for (int i = 0; i <= e.max; ++i)
                if (s == e.names[i]) return i;
            return e.def;
        }
        if (e.kind == Kind::Key) {
            const int vk = hooks_.key_code ? hooks_.key_code(s) : -1;
            return vk < 0 ? e.def : vk;
        }
        try {
            std::size_t used = 0;
            const int v = std::stoi(s, &used);
            const bool bad = used != s.size() || (e.kind == Kind::Toggle && (v < 0 || v > 1)) ||
                             (e.kind == Kind::Number && (v < e.min || v > e.max));
            return bad ? e.def : v;
        } catch (...) {
            return e.def;
        }
    }
    std::string text(const Entry& e, int v) const {
        if (e.kind == Kind::Choice && e.names) return e.names[std::clamp(v, 0, e.max)];
        if (e.kind == Kind::Key) return key_name(v);
        return std::to_string(v);
    }
};

}  // namespace re::menu
