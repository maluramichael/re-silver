#pragma once
// IPv4 addresses and datagrams. No system headers.
#include <cstdint>
#include <string>
#include <vector>

namespace silver::net {

using Bytes = std::vector<uint8_t>;

constexpr uint32_t kThisComputer = 0x7f000001u;  // 127.0.0.1

struct NetAddress {
    uint32_t ip = 0;  // host byte order
    uint16_t port = 0;
};

struct Datagram {
    NetAddress from;
    Bytes data;
};

inline std::string ip_string(uint32_t ip) {
    return std::to_string(ip >> 24) + "." + std::to_string((ip >> 16) & 255) + "." + std::to_string((ip >> 8) & 255) +
           "." + std::to_string(ip & 255);
}

}  // namespace silver::net
