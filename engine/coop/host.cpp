#include "coop/host.h"

#include <algorithm>
#include <exception>
#include <stdexcept>
#include <utility>

#include "coop/delta.h"
#include "core/log.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/mirror.h"

namespace silver::coop {

namespace {

constexpr size_t kMaxPeers = 8;             // also those who have not said who they are
constexpr int kMessagesPerFrame = 16;       // of one guest
constexpr size_t kUnsentLimit = 64 * 1024;  // a guest who does not keep up gets fewer states, not a queue of them
constexpr int64_t kLyingTicks = 10 * game::kTicksPerSecond;  // a fallen guest gets up again (own rule)

}  // namespace

std::unique_ptr<Host> Host::open(const std::string& name, uint16_t port, uint16_t search_port, std::string& error) {
    std::unique_ptr<net::TcpListener> listener = net::TcpListener::open(port, error);
    if (!listener) return nullptr;
    std::unique_ptr<Host> host(new Host(net::printable(name, kMaxName), std::move(listener)));
    if (search_port) {
        std::string why;
        host->search_ = net::LanHost::open(search_port, why);
        if (!host->search_) log_line("Koop: im Netz nicht zu finden: %s", why.c_str());
    }
    log_line("Koop: offen auf Port %d", int(host->port()));
    return host;
}

Host::Host(std::string name, std::unique_ptr<net::TcpListener> listener)
    : name_(std::move(name)), listener_(std::move(listener)) {}

size_t Host::guests() const {
    return size_t(std::count_if(peers_.begin(), peers_.end(), [](const Peer& p) { return p.player > 0; }));
}

std::vector<std::string> Host::names() const {
    std::vector<std::string> out;
    for (const Peer& p : peers_)
        if (p.player) out.push_back(p.name);
    return out;
}

int Host::free_player() const {
    for (int n = 1; n <= kMaxGuests; ++n)
        if (std::none_of(peers_.begin(), peers_.end(), [n](const Peer& p) { return p.player == n; })) return n;
    return 0;
}

void Host::greet(Peer& peer, ByteReader& r) {
    const Hello hello = read_hello(r);
    const int player = free_player();
    if (hello.version != kProtocolVersion || !player) {
        peer.link->send(
            pack_byte(Message::Refused, uint8_t(hello.version != kProtocolVersion ? Refusal::Version : Refusal::Full)));
        peer.link->close();
        return;
    }
    peer.player = player;
    peer.name = hello.name;
    peer.figure = hello.figure;
    peer.link->send(pack_byte(Message::Welcome, uint8_t(player)));
    log_line("Koop: Spieler %d ist da, Figur %s", player, kFigures[hello.figure].name);
}

void Host::read(Peer& peer, game::GameSession* session, bool running, double now) {
    Bytes message;
    for (int i = 0; i < kMessagesPerFrame && peer.link->receive(message); ++i) {
        peer.heard = now;
        ByteReader r({message.data(), message.size()});
        const auto kind = Message(r.u8());
        if (!peer.player) {
            if (kind != Message::Hello) throw std::runtime_error("Co-op: no greeting");
            greet(peer, r);
        } else if (kind == Message::Orders) {
            for (game::Command& c : read_orders(r)) {
                c.player = peer.player;  // whose order it is says the connection, never the message
                if (session && running) session->submit(c);
            }
        } else if (kind != Message::Alive) {
            throw std::runtime_error("Co-op: unknown message");
        }
    }
}

// The hero of a guest: he comes when the host may move, and gets up some time after he has fallen.
void Host::look_after(Peer& peer, game::GameSession& session) {
    const game::Actor* hero = session.guest(peer.player);
    if (!hero) {
        const bool free = session.has_room() && session.input_system() == 1 && !session.dialog().active();
        if (free) session.add_guest(peer.player, kFigures[peer.figure].id);
        peer.dead_since = -1;
        return;
    }
    if (!hero->dead) {
        peer.dead_since = -1;
    } else if (peer.dead_since < 0) {
        peer.dead_since = session.ticks();
    } else if (session.ticks() - peer.dead_since >= kLyingTicks) {
        session.revive_guest(peer.player);
    }
}

void Host::receive(game::GameSession* session, bool running, double now) {
    while (std::unique_ptr<net::TcpLink> link = listener_->accept(kMaxGuestMessage)) {
        if (peers_.size() >= kMaxPeers) continue;
        Peer peer;
        peer.link = std::move(link);
        peer.heard = now;
        peers_.push_back(std::move(peer));
    }
    for (Peer& p : peers_) {
        try {
            read(p, session, running, now);
        } catch (const std::exception& e) {
            log_line("Koop: Spieler %d: %s", p.player, e.what());
            p.link->close();
        }
        if (p.link->is_open() && now - p.heard <= kSilence) {
            if (p.player && session && running) look_after(p, *session);
            continue;
        }
        p.link.reset();
        if (p.player) log_line("Koop: Spieler %d ist weg", p.player);
        if (p.player && session) session->remove_guest(p.player);
    }
    peers_.erase(std::remove_if(peers_.begin(), peers_.end(), [](const Peer& p) { return !p.link; }), peers_.end());
    if (!search_) return;
    net::LanGame about;
    about.port = port();
    about.version = kProtocolVersion;
    about.players = uint8_t(guests() + 1), about.max_players = uint8_t(kMaxGuests + 1);
    about.name = name_;
    if (session && session->has_room()) about.place = session->room().name;
    search_->update(about);
}

void Host::new_session() {
    for (Peer& p : peers_) p.new_game = true, p.sent_tick = -1;
}

void Host::send(const game::GameSession& session, const std::vector<SoundEvent>& sounds, bool running, double now) {
    const Bytes sound_message = sounds.empty() ? Bytes() : pack_sounds(sounds);
    Bytes state;
    for (Peer& p : peers_) {
        if (!p.player) continue;
        if (now >= p.next_alive || p.told_running != running) {
            p.link->send(pack_byte(Message::Alive, running ? 1 : 0));
            p.next_alive = now + kAliveEvery;
            p.told_running = running;
        }
        if (!session.has_room()) continue;
        if (!sound_message.empty() && !p.new_game) p.link->send(sound_message);
        if (p.sent_tick == session.ticks() || p.link->unsent() > kUnsentLimit) continue;
        if (state.empty()) state = game::mirror_session(session);
        const Bytes delta = delta_encode(p.sent, state);
        state_size_ = state.size(), delta_size_ = delta.size();
        p.link->send(pack_state(p.new_game, delta));
        p.new_game = false;
        p.sent = state;
        p.sent_tick = session.ticks();
    }
}

}  // namespace silver::coop
