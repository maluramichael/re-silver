#pragma once
#include <memory>
#include <string>
#include <vector>

#include "coop/protocol.h"
#include "net/lan.h"
#include "net/tcp.h"

namespace silver::game {
class GameSession;
}

namespace silver::coop {

// The side that plays: takes guests in, hands their orders to the session and sends them what became of it. The guests
// never change anything themselves (docs/coop.md).
class Host {
public:
    // port 0: any free one. nullptr with a message for the log if the port is not usable. search_port 0: not to be
    // found in the home network.
    static std::unique_ptr<Host> open(const std::string& name, uint16_t port, uint16_t search_port, std::string& error);

    // The next state belongs to another game than the last one (new or loaded).
    void new_session();
    // Once per frame. session nullptr: no game yet, guests wait. running false: menu, map or movie,
    // orders of the guests are dropped.
    void receive(game::GameSession* session, bool running, double now);
    // Once per frame, after the ticks. sounds: what was heard in them.
    void send(const game::GameSession& session, const std::vector<SoundEvent>& sounds, bool running, double now);

    uint16_t port() const { return listener_->port(); }
    size_t guests() const;
    std::vector<std::string> names() const;
    // Bytes of the last state and of what was sent of it (log).
    size_t state_size() const { return state_size_; }
    size_t delta_size() const { return delta_size_; }

private:
    struct Peer {
        std::unique_ptr<net::TcpLink> link;
        int player = 0;  // 0 until his greeting
        std::string name;
        uint8_t figure = 0;
        double heard = 0, next_alive = 0;
        Bytes sent;  // the state he has
        int64_t sent_tick = -1;
        int64_t dead_since = -1;  // tick
        bool told_running = false;
        bool new_game = true;  // to be told with the next state
    };
    Host(std::string name, std::unique_ptr<net::TcpListener> listener);
    void read(Peer& peer, game::GameSession* session, bool running, double now);
    void greet(Peer& peer, ByteReader& r);
    int free_player() const;
    static void look_after(Peer& peer, game::GameSession& session);

    std::string name_;
    std::unique_ptr<net::TcpListener> listener_;
    std::unique_ptr<net::LanHost> search_;  // nullptr: not to be found
    std::vector<Peer> peers_;
    size_t state_size_ = 0, delta_size_ = 0;
};

}  // namespace silver::coop
