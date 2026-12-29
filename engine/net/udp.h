#pragma once
// Datagrams for the home network. Never waits, asked from the main loop like net/tcp.h. Taken from our own re-gruntz.
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "net/address.h"

namespace silver::net {

constexpr size_t kMaxDatagram = 1200;  // fits into one packet everywhere

class UdpSocket {
public:
    // Bound to the port (0: any free one), may send to everyone. nullptr with a message in error if it does not work.
    // In background mode it reaches this computer only.
    static std::unique_ptr<UdpSocket> open(uint16_t port, std::string& error);
    ~UdpSocket();
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;
    UdpSocket(UdpSocket&&) = delete;
    UdpSocket& operator=(UdpSocket&&) = delete;

    void send_to(const NetAddress& to, const Bytes& data) const;  // an error counts as a lost datagram
    [[nodiscard]] std::optional<Datagram> receive() const;
    uint16_t port() const { return port_; }

private:
    UdpSocket(uintptr_t socket, uint16_t port) : socket_(socket), port_(port) {}
    uintptr_t socket_;
    uint16_t port_;
};

// Where a question to the home network goes: everyone, and the /24 of each own address, because a computer with several
// adapters sends to everyone over one of them only. In background mode this computer alone.
std::vector<uint32_t> broadcast_addresses();

}  // namespace silver::net
