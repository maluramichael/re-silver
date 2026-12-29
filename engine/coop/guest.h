#pragma once
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coop/protocol.h"
#include "net/tcp.h"

namespace silver::coop {

struct HostAddress {
    std::string name;  // IPv4 or a name
    uint16_t port = kGamePort;
};

// The side that watches and orders: sends what its player wants and gets the state of the game back
// (docs/coop.md).
class Guest {
public:
    enum class End : uint8_t {
        None,      // still connected or connecting
        NoAnswer,  // nobody there
        Version,   // the host has another version
        Full,      // no place left
        Lost,      // the host has ended the game or is gone
        Broken,    // what he sent makes no sense
    };

    // nullptr with a message for the log if the address makes no sense.
    static std::unique_ptr<Guest> join(const HostAddress& at, const Hello& hello, double now, std::string& error);

    void update(double now);  // once per frame
    struct Picture {
        Bytes state;            // for game::show_mirror
        bool new_game = false;  // sounds and view of the one before are over
    };
    // The newest state, nothing if there was none since the last call.
    std::optional<Picture> take_state();
    std::vector<SoundEvent> take_sounds();
    void order(const game::Command& c);  // goes out with the next update
    void end(End why);                   // a state could not be shown

    End ended() const { return end_; }
    int player() const { return player_; }                       // 0: not welcomed yet
    bool playing() const { return player_ && !state_.empty(); }  // there is something to show
    bool host_running() const { return host_running_; }

private:
    Guest(std::unique_ptr<net::TcpLink> link, double now) : link_(std::move(link)), heard_(now) {}
    void read(const Bytes& message);

    std::unique_ptr<net::TcpLink> link_;
    double heard_ = 0, next_alive_ = 0;
    int player_ = 0;
    End end_ = End::None;
    bool host_running_ = true;
    bool fresh_ = false, new_game_ = false;
    Bytes state_;
    std::vector<SoundEvent> sounds_;
    std::vector<game::Command> orders_;
};

}  // namespace silver::coop
