// SPDX-License-Identifier: Apache-2.0
// Gemeinsamer Code aller Spiele-Nachbauten (re-playbook common/, HANDBUCH.md Abschnitt 27). In den Projekten ist das
// eine Kopie: nicht dort ändern, sondern hier, und mit tools/sync-common.ps1 holen.
// Nicht-Template-Teil von re/lobby_server.h: Optionen, Adressen, Protokollzeilen, UDP-Socket (Winsock und POSIX).
#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <cstdlib>
#include <cstring>

#include "re/lobby_server.h"

namespace re::lobby {

namespace {

struct Setting {
    const char* suffix;  // Umgebung <PRÄFIX>_<suffix>
    const char* option;
    bool flag;
};
const Setting kSettings[] = {
    {"BIND", "-bind", false},
    {"PORT", "-port", false},
    {"EXPIRY", "-expiry", false},
    {"MAX_SESSIONS", "-max-sessions", false},
    {"MAX_PER_ADDRESS", "-max-per-address", false},
    {"RATE", "-rate", false},
    {"BURST", "-burst", false},
    {"STATUS", "-status", false},
    {"LOG_ADDRESSES", "-log-addresses", true},
};

bool number(const std::vector<std::string>& args, size_t& i, double* out) {
    if (i + 1 >= args.size()) return false;
    char* end = nullptr;
    const double v = std::strtod(args[i + 1].c_str(), &end);
    if (args[i + 1].empty() || !end || *end != 0) return false;
    *out = v;
    ++i;
    return true;
}

}  // namespace

std::vector<std::string> collect_arguments(const ServerSpec& spec, int argc, char** argv) {
    std::vector<std::string> args;
    for (const Setting& s : kSettings) {
        const std::string name = std::string(spec.env_prefix) + "_" + s.suffix;
        const char* v = std::getenv(name.c_str());  // NOLINT(concurrency-mt-unsafe): vor allen Threads
        if (!v || !*v) continue;
        if (s.flag) {
            if (std::strcmp(v, "0") != 0) args.emplace_back(s.option);
        } else {
            args.emplace_back(s.option);
            args.emplace_back(v);
        }
    }
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
    return args;
}

Options parse_options(const ServerSpec& spec, const std::vector<std::string>& args) {
    Options o;
    o.port = spec.default_port;
    o.status = spec.default_status;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        double v = 0;
        if (a == "-bind" && i + 1 < args.size()) {
            if (!parse_ipv4(args[++i], &o.bind_ip)) o.error = "-bind erwartet eine IPv4-Adresse (a.b.c.d)";
        } else if (a == "-port" && number(args, i, &v) && v >= 1 && v <= 65535) {
            o.port = uint16_t(v);
        } else if (a == "-expiry" && number(args, i, &v) && v >= 5) {
            o.cfg.expiry = v;
        } else if (a == "-max-sessions" && number(args, i, &v) && v >= 1) {
            o.cfg.max_sessions = size_t(v);
        } else if (a == "-max-per-address" && number(args, i, &v) && v >= 1) {
            o.cfg.max_per_address = size_t(v);
        } else if (a == "-rate" && number(args, i, &v) && v > 0) {
            o.cfg.rate_per_second = v;
        } else if (a == "-burst" && number(args, i, &v) && v >= 1) {
            o.cfg.rate_burst = v;
        } else if (a == "-status" && number(args, i, &v) && v >= 0) {
            o.status = v;
        } else if (a == "-quit" && number(args, i, &v) && v > 0) {
            o.quit = v;
        } else if (a == "-health") {
            o.health = true;
        } else if (a == "-log-addresses") {
            o.log_addresses = true;
        } else if (a == "-h" || a == "-help" || a == "--help") {
            o.help = true;
        } else {
            o.error = "unbekannte oder unvollständige Option: " + a;
        }
        if (!o.error.empty()) return o;
    }
    // Die Hosts frischen mindestens dreimal je Ablaufzeit auf (re-sacredgold).
    if (o.cfg.refresh_seconds * 2 >= o.cfg.expiry)
        o.cfg.refresh_seconds = uint16_t(o.cfg.expiry / 3 < 2 ? 2 : o.cfg.expiry / 3);
    return o;
}

void print_usage(const ServerSpec& spec) {
    std::printf(
        "%s: %s\n"
        "  %s [-bind <ip>] [-port <n>] [-expiry <s>] [-max-sessions <n>] [-max-per-address <n>] [-rate <je s>]\n"
        "     [-burst <n>] [-status <s>] [-quit <s>] [-log-addresses] [-health] [-help]\n"
        "Vorgaben: 0.0.0.0, UDP %u, Ablauf 30 s, 512 Sitzungen, 4 je Adresse, 10 Anfragen je s (30 auf einmal),\n"
        "          Statuszeile alle %g s (0 aus). -health: Exit 0, wenn der Server hier die Liste beantwortet.\n"
        "Umgebung: %s_BIND, _PORT, _EXPIRY, _MAX_SESSIONS, _MAX_PER_ADDRESS, _RATE, _BURST, _STATUS,\n"
        "          _LOG_ADDRESSES (Optionen gehen vor)\n",
        spec.program, spec.summary, spec.program, unsigned(spec.default_port), spec.default_status, spec.env_prefix);
}

bool parse_ipv4(const std::string& text, uint32_t* ip) {
    uint32_t v = 0;
    int parts = 0;
    size_t i = 0;
    while (parts < 4) {
        if (i >= text.size() || text[i] < '0' || text[i] > '9') return false;
        uint32_t part = 0;
        size_t digits = 0;
        while (i < text.size() && text[i] >= '0' && text[i] <= '9' && digits < 4) {
            part = part * 10 + uint32_t(text[i++] - '0');
            ++digits;
        }
        if (part > 255 || digits > 3) return false;
        v = (v << 8) | part;
        if (++parts < 4) {
            if (i >= text.size() || text[i] != '.') return false;
            ++i;
        }
    }
    if (i != text.size()) return false;
    *ip = v;
    return true;
}

std::string ip_text(uint32_t ip) {
    return std::to_string(ip >> 24) + "." + std::to_string((ip >> 16) & 255) + "." + std::to_string((ip >> 8) & 255) +
           "." + std::to_string(ip & 255);
}

std::string show_address(uint32_t ip, uint16_t port, bool full) {
    if (full) return ip_text(ip) + ":" + std::to_string(port);
    // Letzter Teil unkenntlich: genug, um Hosts im Protokoll zu unterscheiden, ohne Adressen zu sammeln.
    const std::string s = ip_text(ip & 0xffffff00u);
    return s.substr(0, s.rfind('.')) + ".x:" + std::to_string(port);
}

void log_line(const std::string& msg) {
    char stamp[32];
    const std::time_t t = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);
    std::printf("%s %s\n", stamp, msg.c_str());
    std::fflush(stdout);
}

#ifdef _WIN32
using Native = SOCKET;
constexpr Native kNone = INVALID_SOCKET;
#else
using Native = int;
constexpr Native kNone = -1;
#endif

UdpSocket::~UdpSocket() {
    if (handle_ != -1) {
#ifdef _WIN32
        ::closesocket(Native(handle_));
#else
        ::close(Native(handle_));
#endif
    }
#ifdef _WIN32
    if (wsa_) WSACleanup();
#endif
}

bool UdpSocket::open(uint32_t ip, uint16_t port, std::string* error) {
#ifdef _WIN32
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        if (error) *error = "WSAStartup fehlgeschlagen";
        return false;
    }
    wsa_ = true;
#endif
    const Native s = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == kNone) {
        if (error) *error = "kein UDP-Socket";
        return false;
    }
    handle_ = intptr_t(s);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(ip);
    a.sin_port = htons(port);
    if (::bind(s, reinterpret_cast<const sockaddr*>(&a), sizeof(a)) != 0) {
        if (error) *error = "Port " + std::to_string(port) + " auf " + ip_text(ip) + " lässt sich nicht öffnen";
        return false;
    }
    return true;
}

uint16_t UdpSocket::local_port() const {
    sockaddr_in a{};
#ifdef _WIN32
    int len = sizeof(a);
#else
    socklen_t len = sizeof(a);
#endif
    if (handle_ == -1 || ::getsockname(Native(handle_), reinterpret_cast<sockaddr*>(&a), &len) != 0) return 0;
    return ntohs(a.sin_port);
}

void UdpSocket::send(uint32_t ip, uint16_t port, const std::vector<uint8_t>& data) {
    if (handle_ == -1) return;
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(ip);
    a.sin_port = htons(port);
    ::sendto(Native(handle_), reinterpret_cast<const char*>(data.data()), int(data.size()), 0,
             reinterpret_cast<const sockaddr*>(&a), sizeof(a));
}

bool UdpSocket::receive(uint32_t* ip, uint16_t* port, std::vector<uint8_t>* data, int timeout_ms) {
    if (handle_ == -1) return false;
    const Native s = Native(handle_);
    fd_set set;
    FD_ZERO(&set);
    FD_SET(s, &set);
    timeval tv{timeout_ms / 1000, (timeout_ms % 1000) * 1000};
    if (::select(int(s) + 1, &set, nullptr, nullptr, &tv) <= 0) return false;
    uint8_t buf[2048];
    sockaddr_in a{};
#ifdef _WIN32
    int len = sizeof(a);
#else
    socklen_t len = sizeof(a);
#endif
    const auto n =
        ::recvfrom(s, reinterpret_cast<char*>(buf), int(sizeof(buf)), 0, reinterpret_cast<sockaddr*>(&a), &len);
    if (n < 0) return false;  // Windows: ICMP "Port nicht erreichbar" einer früheren Sendung, einfach weiter
    *ip = ntohl(a.sin_addr.s_addr);
    *port = ntohs(a.sin_port);
    data->assign(buf, buf + n);
    return true;
}

}  // namespace re::lobby
