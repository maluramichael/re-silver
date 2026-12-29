#include "net/lan.h"

#include <algorithm>
#include <random>
#include <stdexcept>
#include <utility>

#include "core/bytes.h"

namespace silver::net {

namespace {

constexpr uint32_t kQuestion = 0x3f564c53u;  // "SLV?"
constexpr uint32_t kAnswer = 0x21564c53u;    // "SLV!"
// The question is longer than an answer: nobody can use a host to send more to a forged sender than he sent himself.
constexpr size_t kQuestionBytes = 160;
constexpr size_t kMaxText = 40;
constexpr double kAskEvery = 1.0;
constexpr double kForgetAfter = 6.0;
constexpr size_t kMaxGames = 32;  // anyone in the network can answer
constexpr int kMaxPacketsPerUpdate = 64;

uint32_t random_number() {
    return uint32_t(std::random_device{}());
}

void put(Bytes& out, uint64_t v, int bytes) {
    for (int i = 0; i < bytes; ++i) out.push_back(uint8_t(v >> (8 * i)));
}

void put_text(Bytes& out, const std::string& s) {
    const std::string t = printable(s, kMaxText);
    put(out, t.size(), 1);
    out.insert(out.end(), t.begin(), t.end());
}

std::string text(ByteReader& r) {
    const std::string s = r.chars(r.u8());
    return printable(s, kMaxText);
}

}  // namespace

std::string printable(const std::string& text, size_t length) {
    std::string out;
    for (const char c : text) {
        const auto u = static_cast<unsigned char>(c);
        if (out.size() < length && u >= 0x20 && u != 0x7f && (u < 0x80 || u >= 0xa0)) out += c;
    }
    return out;
}

std::unique_ptr<LanHost> LanHost::open(uint16_t udp_port, std::string& error) {
    std::unique_ptr<UdpSocket> socket = UdpSocket::open(udp_port, error);
    if (!socket) return nullptr;
    return std::unique_ptr<LanHost>(new LanHost(std::move(socket)));
}

LanHost::LanHost(std::unique_ptr<UdpSocket> socket) : socket_(std::move(socket)), token_(random_number()) {}

void LanHost::update(const LanGame& game) {
    for (int i = 0; i < kMaxPacketsPerUpdate; ++i) {
        const std::optional<Datagram> packet = socket_->receive();
        if (!packet) return;
        const ByteView view(packet->data.data(), packet->data.size());
        if (view.size != kQuestionBytes || view.read<uint32_t>(0) != kQuestion) continue;
        Bytes answer;
        put(answer, kAnswer, 4);
        put(answer, view.read<uint32_t>(4), 4);
        put(answer, token_, 4);
        put(answer, game.version, 4);
        put(answer, game.port, 2);
        put(answer, game.players, 1);
        put(answer, game.max_players, 1);
        put_text(answer, game.name);
        put_text(answer, game.place);
        socket_->send_to(packet->from, answer);
    }
}

std::unique_ptr<LanSearch> LanSearch::open(uint16_t udp_port, std::string& error) {
    std::unique_ptr<UdpSocket> socket = UdpSocket::open(0, error);
    if (!socket) return nullptr;
    return std::unique_ptr<LanSearch>(new LanSearch(std::move(socket), udp_port));
}

LanSearch::LanSearch(std::unique_ptr<UdpSocket> socket, uint16_t udp_port)
    : socket_(std::move(socket)), everyone_(broadcast_addresses()), udp_port_(udp_port), nonce_(random_number()) {}

void LanSearch::update(double now) {
    for (int i = 0; i < kMaxPacketsPerUpdate; ++i) {
        const std::optional<Datagram> packet = socket_->receive();
        if (!packet) break;
        try {
            take(*packet, now);
        } catch (const std::out_of_range&) {
            continue;  // cut off or not from us
        }
    }
    for (size_t i = games_.size(); i-- > 0;) {
        if (now - heard_[i] < kForgetAfter) continue;
        games_.erase(games_.begin() + std::ptrdiff_t(i));
        heard_.erase(heard_.begin() + std::ptrdiff_t(i));
    }
    if (now < next_question_) return;
    next_question_ = now + kAskEvery;
    Bytes question;
    put(question, kQuestion, 4);
    put(question, nonce_, 4);
    question.resize(kQuestionBytes);
    for (const uint32_t ip : everyone_) socket_->send_to({ip, udp_port_}, question);
    // A Wi-Fi loses broadcasts easily, so a host that has answered once is also asked directly.
    for (const LanGame& g : games_) socket_->send_to({g.ip, udp_port_}, question);
}

void LanSearch::take(const Datagram& answer, double now) {
    ByteReader r({answer.data.data(), answer.data.size()});
    if (r.u32() != kAnswer || r.u32() != nonce_) return;
    LanGame game;
    game.token = r.u32();
    game.version = r.u32();
    game.port = r.u16();
    game.players = r.u8(), game.max_players = r.u8();
    game.name = text(r), game.place = text(r);
    game.ip = answer.from.ip;
    if (!game.port) return;
    const auto known =
        std::find_if(games_.begin(), games_.end(), [&game](const LanGame& g) { return g.token == game.token; });
    if (known != games_.end()) {
        heard_[size_t(known - games_.begin())] = now;
        *known = std::move(game);
    } else if (games_.size() < kMaxGames) {
        games_.push_back(std::move(game));
        heard_.push_back(now);
    }
}

}  // namespace silver::net
