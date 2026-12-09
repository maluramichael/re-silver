// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
//
// Programmrahmen eines Lobby-Servers (HANDBUCH.md Abschnitt 40): die Schleife um einen UDP-Socket und re::lobby::
// Registry<P>. Das Spiel schreibt nur sein Protokoll P (re/lobby.h) und eine main:
//     int main(int argc, char** argv) { return re::lobby::serve<MyProtocol>(kSpec, argc, argv); }
//
//   <programm> [-bind <ip>] [-port <n>] [-expiry <s>] [-max-sessions <n>] [-max-per-address <n>] [-rate <je s>]
//              [-burst <n>] [-status <s>] [-quit <s>] [-log-addresses] [-health] [-help]
// Jede Option auch als Umgebungsvariable <PRÄFIX>_BIND, _PORT, _EXPIRY, _MAX_SESSIONS, _MAX_PER_ADDRESS, _RATE, _BURST,
// _STATUS, _LOG_ADDRESSES (gesetzt und nicht "0"); die Kommandozeile geht vor. Ungültige Werte beenden mit 2.
// -health fragt den Server auf dieser Maschine (Bind-Adresse, bei 0.0.0.0 127.0.0.1) nach der Liste und endet mit 0 bei
// Antwort binnen 2 s, sonst 1: Gesundheitsprüfung im Image ohne Shell. Protokoll nach stdout; Adressen nur mit
// -log-addresses vollständig, sonst mit unkenntlich gemachtem letzten Teil. Nichts auf der Platte.
#pragma once
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

#include "re/lobby.h"

namespace re::lobby {

struct ServerSpec {
    const char* program;     // Name im Protokoll und in -help, z. B. "nfsu-lobby"
    const char* summary;     // eine Zeile für -help
    const char* env_prefix;  // z. B. "NFSU_LOBBY"
    uint16_t default_port;   // z. B. 26191
    double default_status;   // Sekunden zwischen Statuszeilen, 0 aus
};

struct Options {
    Config cfg;
    uint32_t bind_ip = 0;  // 0.0.0.0
    uint16_t port = 0;
    double status = 0, quit = 0;
    bool log_addresses = false, health = false, help = false;
    std::string error;  // nicht leer: Aufruf falsch, Exitcode 2
};

// Optionen aus der Umgebung (<PRÄFIX>_...), danach die der Kommandozeile.
std::vector<std::string> collect_arguments(const ServerSpec& spec, int argc, char** argv);
// Reine Funktion, ohne Socket prüfbar.
Options parse_options(const ServerSpec& spec, const std::vector<std::string>& args);
void print_usage(const ServerSpec& spec);

bool parse_ipv4(const std::string& text, uint32_t* ip);
std::string ip_text(uint32_t ip);
// a.b.c.d:port, ohne full mit unkenntlich gemachtem letzten Teil: a.b.c.x:port.
std::string show_address(uint32_t ip, uint16_t port, bool full);
// Zeile mit Zeitstempel nach stdout, sofort geschrieben.
void log_line(const std::string& msg);

// UDP über IPv4, Winsock oder POSIX; nur für den Rahmen.
class UdpSocket {
public:
    UdpSocket() = default;
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;
    ~UdpSocket();
    bool open(uint32_t ip, uint16_t port, std::string* error);
    uint16_t local_port() const;
    void send(uint32_t ip, uint16_t port, const std::vector<uint8_t>& data);
    // Wartet höchstens timeout_ms auf ein Datagramm.
    bool receive(uint32_t* ip, uint16_t* port, std::vector<uint8_t>* data, int timeout_ms);

private:
    intptr_t handle_ = -1;
    bool wsa_ = false;
};

namespace detail {
inline volatile std::sig_atomic_t g_stop = 0;  // NOLINT: Signalbehandler
inline void on_signal(int) {
    g_stop = 1;
}
inline double clock_seconds() {
    using namespace std::chrono;
    static const steady_clock::time_point start = steady_clock::now();
    return duration<double>(steady_clock::now() - start).count();
}
}  // namespace detail

template <class P>
int health_check(const Options& o) {
    // Ziel: die Bind-Adresse des Servers, bei 0.0.0.0 die eigene Maschine (127.0.0.1). Der eigene Socket hört auf
    // 127.0.0.1, außer das Ziel ist keine Loopback-Adresse (sonst ginge die Anfrage nicht hinaus).
    const uint32_t target = o.bind_ip ? o.bind_ip : 0x7f000001u;
    const bool loopback = (target >> 24) == 127;
    UdpSocket sock;
    if (!sock.open(loopback ? 0x7f000001u : 0, 0, nullptr)) return 1;
    const auto nonce = uint32_t(std::time(nullptr)) ^ 0x52454c42u;
    sock.send(target, o.port, P::health_request(nonce));
    const double until = detail::clock_seconds() + 2.0;
    uint32_t ip = 0;
    uint16_t port = 0;
    std::vector<uint8_t> data;
    while (detail::clock_seconds() < until)
        if (sock.receive(&ip, &port, &data, 100) && P::health_reply(data.data(), data.size(), nonce)) return 0;
    return 1;
}

template <class P>
int serve(const ServerSpec& spec, int argc, char** argv) {
    const Options o = parse_options(spec, collect_arguments(spec, argc, argv));
    if (!o.error.empty()) {
        std::fprintf(stderr, "%s\n", o.error.c_str());
        print_usage(spec);
        return 2;
    }
    if (o.help) {
        print_usage(spec);
        return 0;
    }
    if (o.health) return health_check<P>(o);

    UdpSocket sock;
    std::string err;
    if (!sock.open(o.bind_ip, o.port, &err)) {
        std::fprintf(stderr, "%s: %s\n", spec.program, err.c_str());
        return 1;
    }
    detail::g_stop = 0;
    std::signal(SIGINT, detail::on_signal);
    std::signal(SIGTERM, detail::on_signal);
    log_line(std::string(spec.program) + " hört auf UDP " + ip_text(o.bind_ip) + ":" +
             std::to_string(sock.local_port()) + " (Ablauf " + std::to_string(int(o.cfg.expiry)) + " s)");

    Registry<P> reg(o.cfg);
    std::vector<typename P::Datagram> out;
    typename P::Datagram in;
    const double start = detail::clock_seconds();
    double last_expire = start, last_status = start;
    while (!detail::g_stop) {
        uint32_t ip = 0;
        uint16_t port = 0;
        const bool got = sock.receive(&ip, &port, &in.data, 250);
        const double now = detail::clock_seconds();
        if (o.quit > 0 && now - start > o.quit) break;
        if (got) {
            in.addr.ip = ip;
            in.addr.port = port;
            out.clear();
            const size_t before = reg.sessions().size();
            reg.handle(in, now, &out);
            for (const auto& d : out) sock.send(d.addr.ip, d.addr.port, d.data);
            if (reg.sessions().size() != before)
                log_line(std::string(reg.sessions().size() > before ? "Sitzung angemeldet von "
                                                                    : "Sitzung abgemeldet von ") +
                         show_address(ip, port, o.log_addresses) + " (" + std::to_string(reg.sessions().size()) +
                         " in der Liste)");
        }
        if (now - last_expire >= 1.0) {
            last_expire = now;
            const uint64_t ex = reg.stats().expired;
            reg.expire(now);
            if (reg.stats().expired != ex)
                log_line(std::to_string(reg.stats().expired - ex) + " Sitzung(en) abgelaufen, " +
                         std::to_string(reg.sessions().size()) + " in der Liste");
        }
        if (o.status > 0 && now - last_status >= o.status) {
            last_status = now;
            const Stats& s = reg.stats();
            log_line("Stand: " + std::to_string(reg.sessions().size()) + " Sitzungen, Anfragen " +
                     std::to_string(s.requests) + ", Listen " + std::to_string(s.lists) + ", Beitritte " +
                     std::to_string(s.joins) + ", verworfen " + std::to_string(s.rate_limited) + " (Rate) " +
                     std::to_string(s.malformed) + " (kaputt)");
        }
    }
    log_line(std::string(spec.program) + " beendet");
    return 0;
}

}  // namespace re::lobby
