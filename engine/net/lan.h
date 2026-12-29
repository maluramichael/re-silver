#pragma once
// Games in the home network, found without an address. A player asks everyone on a fixed UDP port, an open game answers
// with a few words about itself. The address of a host is the sender of its answer. Taken from our own re-gruntz.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "net/udp.h"

namespace silver::net {

struct LanGame {
    uint32_t token = 0;  // the same for every answer of one host, so one who is heard twice is listed once
    uint32_t ip = 0;
    uint16_t port = 0;     // TCP port of the game
    uint32_t version = 0;  // of the protocol
    uint8_t players = 0, max_players = 0;
    std::string name;   // of the host, printable
    std::string place;  // room, "gno/boilarea"
};

// Host: answers while the game is open.
class LanHost {
public:
    static std::unique_ptr<LanHost> open(uint16_t udp_port, std::string& error);
    void update(const LanGame& game);  // once per frame, token is set here

private:
    explicit LanHost(std::unique_ptr<UdpSocket> socket);
    std::unique_ptr<UdpSocket> socket_;
    uint32_t token_;
};

// Player: keeps asking and forgets games that stop answering.
class LanSearch {
public:
    static std::unique_ptr<LanSearch> open(uint16_t udp_port, std::string& error);
    void update(double now);  // once per frame, seconds
    const std::vector<LanGame>& games() const { return games_; }

private:
    LanSearch(std::unique_ptr<UdpSocket> socket, uint16_t udp_port);
    void take(const Datagram& answer, double now);

    std::unique_ptr<UdpSocket> socket_;
    std::vector<uint32_t> everyone_;
    uint16_t udp_port_;
    uint32_t nonce_;
    double next_question_ = 0;
    std::vector<LanGame> games_;
    std::vector<double> heard_;  // when, one for each of games_
};

// Letters, digits and signs of the fonts, at most `length` of them.
std::string printable(const std::string& text, size_t length);

}  // namespace silver::net
