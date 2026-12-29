#include "coop/guest.h"

#include <exception>
#include <stdexcept>
#include <utility>

#include "coop/delta.h"
#include "core/log.h"

namespace silver::coop {

namespace {
constexpr double kAnswerWithin = 8.0;      // seconds until a host has to be there
constexpr size_t kMaxSoundsWaiting = 512;  // a guest in a menu does not hear them
}  // namespace

std::unique_ptr<Guest> Guest::join(const std::string& address, uint16_t port, const Hello& hello, double now,
                                   std::string& error) {
    std::unique_ptr<net::TcpLink> link = net::tcp_connect(address, port, kMaxState, error);
    if (!link) return nullptr;
    link->send(pack_hello(hello));
    return std::unique_ptr<Guest>(new Guest(std::move(link), now));
}

void Guest::end(End why) {
    if (end_ != End::None) return;
    end_ = why;
    link_->close();
    log_line("Koop: Verbindung zu Ende (%d)", int(why));
}

void Guest::order(const game::Command& c) {
    if (playing() && orders_.size() < kMaxOrders) orders_.push_back(c);
}

std::optional<Guest::Picture> Guest::take_state() {
    if (!fresh_) return std::nullopt;
    fresh_ = false;
    return Picture{state_, std::exchange(new_game_, false)};
}

std::vector<SoundEvent> Guest::take_sounds() {
    return std::exchange(sounds_, {});
}

void Guest::read(const Bytes& message) {
    ByteReader r({message.data(), message.size()});
    const auto kind = Message(r.u8());
    if (!player_ && kind != Message::Welcome && kind != Message::Refused) throw std::runtime_error("Co-op: no welcome");
    switch (kind) {
        case Message::Welcome:
            player_ = r.u8();
            if (player_ < 1 || player_ > kMaxGuests) throw std::runtime_error("Co-op: number of the player");
            log_line("Koop: dabei als Spieler %d", player_);
            break;
        case Message::Refused:
            end(Refusal(r.u8()) == Refusal::Full ? End::Full : End::Version);
            break;
        case Message::Alive:
            host_running_ = r.u8() != 0;
            break;
        case Message::State:
            new_game_ = r.u8() != 0 || new_game_;
            if (new_game_) sounds_.clear();
            state_ = delta_decode(state_, Bytes(message.begin() + std::ptrdiff_t(r.pos()), message.end()), kMaxState);
            fresh_ = true;
            break;
        case Message::Sounds:
            for (SoundEvent& e : read_sounds(r))
                if (sounds_.size() < kMaxSoundsWaiting) sounds_.push_back(std::move(e));
            break;
        default:
            throw std::runtime_error("Co-op: unknown message");
    }
}

void Guest::update(double now) {
    if (end_ != End::None) return;
    try {
        Bytes message;
        while (end_ == End::None && link_->receive(message)) {
            heard_ = now;
            read(message);
        }
    } catch (const std::exception& e) {
        log_line("Koop: %s", e.what());
        end(End::Broken);
        return;
    }
    if (end_ != End::None) return;
    if (!link_->is_open()) {
        end(player_ ? End::Lost : End::NoAnswer);
    } else if (now - heard_ > (player_ ? kSilence : kAnswerWithin)) {
        end(player_ ? End::Lost : End::NoAnswer);
    } else if (player_ && !orders_.empty()) {
        link_->send(pack_orders(std::exchange(orders_, {})));
        next_alive_ = now + kAliveEvery;
    } else if (player_ && now >= next_alive_) {
        link_->send(pack_byte(Message::Alive, 1));
        next_alive_ = now + kAliveEvery;
    }
}

}  // namespace silver::coop
