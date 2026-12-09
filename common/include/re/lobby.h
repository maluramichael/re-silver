// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
//
// Lobby-Kern (HANDBUCH.md Abschnitt 40): Sitzungen anmelden und auffrischen, Ablauf nach Zeit, Liste in Seiten,
// Vermittlung beim Beitreten (Lochstanzen), Schutz gegen Missbrauch. Ohne Netz und ohne Spielwissen: handle() bekommt
// ein Datagramm mit Absender und liefert die Antworten. Das Spiel steckt nur im Protokoll P (Kopf, Kennung, Kodierung,
// Sitzungsdaten); die Pakete bleiben die des Spiels. Der Server zeigt nur, wer hostet, Spielverkehr läuft nie über ihn.
// Aus re-sacredgold engine/net/master.cpp und re-nfsu engine/net/lobby.cpp (gleicher Ablauf), baut ohne Windows-Header.
//
// Schutz:
//   - Datagramme über P::kMaxDatagram oder ohne die Kennung des Spiels (P::accepts) werden verworfen, bevor sie das
//     Rate-Limit kosten; kaputter Inhalt ebenso (keine Antwort).
//   - Anfragen je IPv4-Adresse mit Eimer-Verfahren begrenzt; darüber still verworfen (keine Antwort an womöglich
//     gefälschte Absender).
//   - Höchstens max_sessions Sitzungen insgesamt und max_per_address je Adresse.
//   - Eine Sitzung ändern oder abmelden darf nur, wer ihren Schlüssel kennt und von derselben Adresse kommt.
//
// Was P liefern muss (alles static):
//   using Address  = ...;  // Felder ip (IPv4, Host-Reihenfolge), port, Methode valid()
//   using Datagram = ...;  // Felder addr (Address), data (std::vector<uint8_t>)
//   using Info     = ...;  // Sitzungsdaten des Spiels mit Feld key (uint64_t)
//   static constexpr size_t kMaxDatagram, kPageSize;
//   bool accepts(const uint8_t*, size_t)                 Kennung des Spiels (billig, vor dem Rate-Limit)
//   Parsed<Info> parse(const uint8_t*, size_t)           Anfrage lesen; Namen säubern und Vorgaben setzt P
//   std::vector<uint8_t> registered(nonce, id, refresh_seconds, const Address& seen)
//   std::vector<uint8_t> refused(nonce, Refuse)
//   std::vector<uint8_t> listing(nonce, page, pages, total, const std::vector<Listed<P>>&)
//   std::vector<uint8_t> join_info(nonce, id, const Address* host)   host nullptr: unbekannte Sitzung
//   std::vector<uint8_t> introduce(id, const Address& player)
//   std::vector<uint8_t> health_request(nonce); bool health_reply(const uint8_t*, size_t, nonce)  (re/lobby_server.h)
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace re::lobby {

struct Config {
    double expiry = 30.0;           // Sekunden ohne Lebenszeichen, dann fällt die Sitzung aus der Liste
    uint16_t refresh_seconds = 10;  // Takt der Lebenszeichen, den der Server den Hosts nennt
    size_t max_sessions = 512;
    size_t max_per_address = 4;
    double rate_per_second = 10;
    double rate_burst = 30;
    size_t max_tracked_addresses = 16384;
};

struct Stats {
    uint64_t requests = 0, rate_limited = 0, malformed = 0, registered = 0, refreshed = 0, unregistered = 0,
             expired = 0, lists = 0, joins = 0, refused = 0;
};

enum class Refuse { BadRequest, PerAddress, Full, Version };

// Was P::parse aus einem Datagramm liest. Ignore: kaputt (verwerfen, zählt als malformed). WrongVersion: kaputt,
// aber mit Ablehnung beantworten (wann, entscheidet P: die Antwort darf nicht größer sein als die Anfrage).
enum class Kind { Ignore, WrongVersion, Register, Unregister, List, Join };

template <class Info>
struct Parsed {
    Kind kind = Kind::Ignore;
    uint32_t nonce = 0;
    uint64_t key = 0;   // Unregister
    uint32_t id = 0;    // Join
    uint16_t page = 0;  // List
    Info info{};        // Register
};

template <class P>
struct Session {
    uint32_t id = 0;
    typename P::Address host{};
    typename P::Info info{};
    double created = 0, last_seen = 0;
};

template <class P>
struct Listed {
    const Session<P>* session;
    uint16_t age_seconds;
};

// Eimer je Adresse: rate Marken je Sekunde, höchstens burst; jede Anfrage kostet eine.
class RateLimiter {
public:
    RateLimiter(double rate, double burst, size_t max_entries) : rate_(rate), burst_(burst), max_(max_entries) {}
    bool allow(uint32_t ip, double now) {
        auto it = buckets_.find(ip);
        if (it == buckets_.end()) {
            if (buckets_.size() >= max_) {
                prune(now);
                if (buckets_.size() >= max_) return false;  // Tabelle voll: neue Adressen warten
            }
            it = buckets_.emplace(ip, Bucket{burst_, now}).first;
        }
        Bucket& b = it->second;
        b.tokens = (std::min)(burst_, b.tokens + (now - b.last) * rate_);
        b.last = now;
        if (b.tokens < 1.0) return false;
        b.tokens -= 1.0;
        return true;
    }
    // Vergisst Adressen, deren Eimer wieder voll ist.
    void prune(double now) {
        for (auto it = buckets_.begin(); it != buckets_.end();) {
            if (it->second.tokens + (now - it->second.last) * rate_ >= burst_)
                it = buckets_.erase(it);
            else
                ++it;
        }
    }
    size_t size() const { return buckets_.size(); }

private:
    struct Bucket {
        double tokens, last;
    };
    double rate_, burst_;
    size_t max_;
    std::unordered_map<uint32_t, Bucket> buckets_;
};

template <class P>
class Registry {
public:
    using Address = typename P::Address;
    using Datagram = typename P::Datagram;

    explicit Registry(const Config& cfg = Config())
        : cfg_(cfg), limiter_(cfg.rate_per_second, cfg.rate_burst, cfg.max_tracked_addresses) {}

    void handle(const Datagram& in, double now, std::vector<Datagram>* out) {
        handle(in.addr, in.data.data(), in.data.size(), now, out);
    }

    // Ein Datagramm vom Absender from; Antworten an out (Ziel und Inhalt).
    void handle(const Address& from, const uint8_t* data, size_t n, double now, std::vector<Datagram>* out) {
        ++stats_.requests;
        if (!from.valid() || n > P::kMaxDatagram || !P::accepts(data, n)) {
            ++stats_.malformed;
            return;
        }
        if (!limiter_.allow(from.ip, now)) {
            ++stats_.rate_limited;
            return;
        }
        Parsed<typename P::Info> req = P::parse(data, n);
        switch (req.kind) {
            case Kind::Register:
                on_register(from, req, now, out);
                return;
            case Kind::Unregister:
                on_unregister(from, req.key);
                return;
            case Kind::List:
                on_list(from, req, now, out);
                return;
            case Kind::Join:
                on_join(from, req, out);
                return;
            case Kind::WrongVersion:
                ++stats_.malformed;
                refuse(from, req.nonce, Refuse::Version, out);
                return;
            case Kind::Ignore:
                ++stats_.malformed;
                return;
        }
    }

    // Abgelaufene Sitzungen und volle Eimer vergessen (etwa jede Sekunde aufrufen).
    void expire(double now) {
        const size_t before = sessions_.size();
        sessions_.erase(std::remove_if(sessions_.begin(), sessions_.end(),
                                       [&](const Session<P>& s) { return now - s.last_seen > cfg_.expiry; }),
                        sessions_.end());
        stats_.expired += before - sessions_.size();
        limiter_.prune(now);
    }

    const std::vector<Session<P>>& sessions() const { return sessions_; }
    const Stats& stats() const { return stats_; }
    const Config& config() const { return cfg_; }
    size_t tracked_addresses() const { return limiter_.size(); }

private:
    void send(const Address& to, std::vector<uint8_t> data, std::vector<Datagram>* out) {
        Datagram d;
        d.addr = to;
        d.data = std::move(data);
        out->push_back(std::move(d));
    }
    void refuse(const Address& to, uint32_t nonce, Refuse why, std::vector<Datagram>* out) {
        ++stats_.refused;
        send(to, P::refused(nonce, why), out);
    }

    void on_register(const Address& from, Parsed<typename P::Info>& req, double now, std::vector<Datagram>* out) {
        auto s = std::find_if(sessions_.begin(), sessions_.end(),
                              [&](const Session<P>& o) { return o.info.key == req.info.key; });
        if (s != sessions_.end() && s->host.ip != from.ip) {
            refuse(from, req.nonce, Refuse::BadRequest, out);
            return;
        }
        if (s == sessions_.end()) {
            const auto same = size_t(std::count_if(sessions_.begin(), sessions_.end(),
                                                   [&](const Session<P>& o) { return o.host.ip == from.ip; }));
            if (same >= cfg_.max_per_address || sessions_.size() >= cfg_.max_sessions) {
                refuse(from, req.nonce, same >= cfg_.max_per_address ? Refuse::PerAddress : Refuse::Full, out);
                return;
            }
            Session<P> fresh;
            fresh.id = next_id_++;
            if (next_id_ == 0) next_id_ = 1;
            fresh.created = now;
            sessions_.push_back(fresh);
            s = sessions_.end() - 1;
            ++stats_.registered;
        } else {
            ++stats_.refreshed;
        }
        s->info = std::move(req.info);
        s->host = from;  // Adresse, wie der Server sie sieht (hinter NAT die öffentliche)
        s->last_seen = now;
        send(from, P::registered(req.nonce, s->id, cfg_.refresh_seconds, from), out);
    }

    void on_unregister(const Address& from, uint64_t key) {
        const auto it = std::find_if(sessions_.begin(), sessions_.end(),
                                     [&](const Session<P>& s) { return s.info.key == key && s.host.ip == from.ip; });
        if (it == sessions_.end()) return;
        sessions_.erase(it);
        ++stats_.unregistered;
    }

    void on_list(const Address& from, const Parsed<typename P::Info>& req, double now, std::vector<Datagram>* out) {
        ++stats_.lists;
        const size_t total = sessions_.size();
        const auto pages = uint16_t((std::max)(size_t(1), (total + P::kPageSize - 1) / P::kPageSize));
        std::vector<Listed<P>> entries;
        const size_t first = size_t(req.page) * P::kPageSize;
        for (size_t i = first; i < total && i < first + P::kPageSize; ++i) {
            const double age = now - sessions_[i].created;
            entries.push_back({&sessions_[i], uint16_t(age < 0 ? 0 : (age > 65535 ? 65535 : age))});
        }
        send(from, P::listing(req.nonce, req.page, pages, uint16_t((std::min)(total, size_t(65535))), entries), out);
    }

    void on_join(const Address& from, const Parsed<typename P::Info>& req, std::vector<Datagram>* out) {
        ++stats_.joins;
        const auto it =
            std::find_if(sessions_.begin(), sessions_.end(), [&](const Session<P>& s) { return s.id == req.id; });
        send(from, P::join_info(req.nonce, req.id, it == sessions_.end() ? nullptr : &it->host), out);
        // Der Host schickt dem Spieler daraufhin ein Paket und öffnet so seine NAT-Zuordnung (Lochstanzen).
        if (it != sessions_.end()) send(it->host, P::introduce(req.id, from), out);
    }

    Config cfg_;
    RateLimiter limiter_;
    std::vector<Session<P>> sessions_;
    uint32_t next_id_ = 1;
    Stats stats_;
};

}  // namespace re::lobby
