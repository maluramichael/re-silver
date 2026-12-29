#include "net/udp.h"

#include <array>

#include "net/sockets.h"
#include "platform/window.h"

namespace silver::net {

namespace {

constexpr int kMaxDropped = 16;  // useless datagrams in one call, so a flood does not hold it up

// The next datagram may still be good: an earlier one found nobody, or this one is longer than ours.
bool only_this_one_failed() {
#ifdef _WIN32
    const int error = WSAGetLastError();
    return error == WSAECONNRESET || error == WSAEMSGSIZE;
#else
    return errno == ECONNREFUSED || errno == EINTR;
#endif
}

sockaddr_in socket_address(uint32_t ip, uint16_t port) {
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(ip);
    return addr;
}

}  // namespace

std::unique_ptr<UdpSocket> UdpSocket::open(uint16_t port, std::string& error) {
    if (!wsa_start()) {
        error = "Winsock 2 not available";
        return nullptr;
    }
    const SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in addr = socket_address(background_mode() ? INADDR_LOOPBACK : INADDR_ANY, port);
    SocketLen size = sizeof(addr);
    const int on = 1;
    if (s == INVALID_SOCKET || !set_nonblocking(s) ||
        bind(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0 ||
        setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&on), sizeof(on)) != 0 ||
        getsockname(s, reinterpret_cast<sockaddr*>(&addr), &size) != 0) {
        error = socket_error("UDP");
        if (s != INVALID_SOCKET) closesocket(s);
        WSACleanup();
        return nullptr;
    }
    return std::unique_ptr<UdpSocket>(new UdpSocket(uintptr_t(s), ntohs(addr.sin_port)));
}

UdpSocket::~UdpSocket() {
    closesocket(SOCKET(socket_));
    WSACleanup();
}

void UdpSocket::send_to(const NetAddress& to, const Bytes& data) const {
    if (background_mode() && to.ip != kThisComputer) return;
    const sockaddr_in addr = socket_address(to.ip, to.port);
    sendto(SOCKET(socket_), reinterpret_cast<const char*>(data.data()), int(data.size()), 0,
           reinterpret_cast<const sockaddr*>(&addr), sizeof(addr));
}

std::optional<Datagram> UdpSocket::receive() const {
    std::array<char, kMaxDatagram + 1> buffer{};  // one more to notice longer ones
    for (int tries = 0; tries < kMaxDropped; ++tries) {
        sockaddr_in from = {};
        SocketLen size = sizeof(from);
        const auto n =
            recvfrom(SOCKET(socket_), buffer.data(), int(buffer.size()), 0, reinterpret_cast<sockaddr*>(&from), &size);
        if (n < 0) {
            if (only_this_one_failed()) continue;
            return std::nullopt;
        }
        if (size_t(n) <= kMaxDatagram)
            return Datagram{{ntohl(from.sin_addr.s_addr), ntohs(from.sin_port)},
                            Bytes(buffer.data(), buffer.data() + n)};
    }
    return std::nullopt;
}

std::vector<uint32_t> broadcast_addresses() {
    if (background_mode()) return {kThisComputer};
    std::vector<uint32_t> to{INADDR_BROADCAST};
    if (!wsa_start()) return to;
    char name[256] = {};
    addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* found = nullptr;
    if (gethostname(name, int(sizeof(name) - 1)) == 0 && getaddrinfo(name, nullptr, &hints, &found) == 0) {
        for (const addrinfo* a = found; a; a = a->ai_next) {
            const uint32_t ip = ntohl(reinterpret_cast<const sockaddr_in*>(a->ai_addr)->sin_addr.s_addr);
            // ponytail: takes every home network for a /24. The netmask of each adapter would take GetAdaptersInfo.
            if (ip >> 24 != 127) to.push_back(ip | 0xff);
        }
        freeaddrinfo(found);
    }
    WSACleanup();
    return to;
}

}  // namespace silver::net
