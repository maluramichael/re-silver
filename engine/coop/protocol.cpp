#include "coop/protocol.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "game/state_bytes.h"
#include "net/lan.h"

namespace silver::coop {

using game::Command;
using game::StateWriter;

namespace {

constexpr uint32_t kMagic = 0x43564c53u;  // "SLVC"
constexpr float kFarthest = 1.0e6f;       // no room is that large
constexpr size_t kMaxSounds = 256;
constexpr size_t kMaxPath = 200;

[[noreturn]] void broken(const char* what) {
    throw std::runtime_error(std::string("Co-op: broken message: ") + what);
}

float coordinate(ByteReader& r) {
    const auto v = r.read<float>();
    if (!std::isfinite(v) || std::fabs(v) > kFarthest) broken("coordinate");
    return v;
}

Vec3 vector(ByteReader& r) {
    Vec3 v;
    v.x = coordinate(r), v.y = coordinate(r), v.z = coordinate(r);
    return v;
}

bool flag(ByteReader& r) {
    return r.u8() != 0;
}

int32_t between(ByteReader& r, int32_t low, int32_t high) {
    const int32_t v = r.i32();
    if (v < low || v > high) broken("number");
    return v;
}

std::string text(ByteReader& r, size_t longest) {
    const uint32_t n = r.u32();
    if (n > longest || n > r.remaining()) broken("text");
    return r.chars(n);
}

// A guest plays the files the host names, but only those of the game.
std::string file_name(ByteReader& r) {
    std::string s = text(r, kMaxPath);
    if (s.find("..") != std::string::npos || s.find(':') != std::string::npos ||
        (!s.empty() && (s[0] == '/' || s[0] == '\\')))
        broken("file name");
    return s;
}

void write_order(StateWriter& w, const Command& c) {
    w.u8(uint8_t(c.kind));
    w.vec(c.target), w.vec(c.direction);
    w.b(c.run), w.b(c.area), w.b(c.has_point);
    w.i32(c.exit), w.u8(uint8_t(c.action)), w.i32(c.target_actor);
    w.i32(c.orb), w.i32(c.level), w.i32(c.shots), w.i32(c.item);
}

Command read_order(ByteReader& r) {
    Command c;
    const uint8_t kind = r.u8();
    if (kind > uint8_t(Command::Kind::CancelPickUp)) broken("order");
    c.kind = Command::Kind(kind);
    c.target = vector(r), c.direction = vector(r);
    const float length = std::hypot(c.direction.x, c.direction.z);  // more than 1 would be faster than running
    if (length > 1.0f) c.direction.x /= length, c.direction.z /= length;
    c.run = flag(r), c.area = flag(r), c.has_point = flag(r);
    c.exit = between(r, -1, 255);
    const uint8_t action = r.u8();
    if (action > uint8_t(Command::Action::Ranged)) broken("action");
    c.action = Command::Action(action);
    c.target_actor = r.i32();
    c.orb = between(r, -1, 7), c.level = between(r, -1, 2), c.shots = between(r, -1, 5);
    c.item = r.i32();
    return c;
}

StateWriter begin(Message kind) {
    StateWriter w;
    w.u8(uint8_t(kind));
    return w;
}

}  // namespace

Bytes pack_hello(const Hello& hello) {
    StateWriter w = begin(Message::Hello);
    w.u32(kMagic), w.u32(hello.version);
    w.str(net::printable(hello.name, kMaxName)), w.u8(hello.figure);
    return w.bytes();
}

// The version comes first and is checked by the caller: behind it another version may look different.
Hello read_hello(ByteReader& r) {
    Hello h;
    if (r.u32() != kMagic) broken("greeting");
    h.version = r.u32();
    if (h.version != kProtocolVersion) return h;
    h.name = net::printable(text(r, kMaxName), kMaxName);
    h.figure = r.u8();
    if (h.figure >= kFigures.size()) broken("figure");
    return h;
}

Bytes pack_byte(Message kind, uint8_t value) {
    return {uint8_t(kind), value};
}

Bytes pack_orders(const std::vector<Command>& orders) {
    StateWriter w = begin(Message::Orders);
    const size_t n = std::min(orders.size(), kMaxOrders);
    w.u8(uint8_t(n));
    for (size_t i = 0; i < n; ++i) write_order(w, orders[i]);
    return w.bytes();
}

std::vector<Command> read_orders(ByteReader& r) {
    const size_t n = r.u8();
    if (n > kMaxOrders) broken("number of orders");
    std::vector<Command> orders(n);
    for (Command& c : orders) c = read_order(r);
    if (r.remaining() != 0) broken("data behind the orders");
    return orders;
}

Bytes pack_sounds(const std::vector<SoundEvent>& sounds) {
    StateWriter w = begin(Message::Sounds);
    const size_t n = std::min(sounds.size(), kMaxSounds);
    w.u32(uint32_t(n));
    for (size_t i = 0; i < n; ++i) {
        const SoundEvent& e = sounds[i];
        w.u8(uint8_t(e.kind));
        w.i32(e.handle), w.i32(e.set), w.i32(e.number);
        w.b(e.loop), w.b(e.has_pos), w.vec(e.pos);
        w.str(e.name);
    }
    return w.bytes();
}

std::vector<SoundEvent> read_sounds(ByteReader& r) {
    const uint32_t n = r.u32();
    if (n > kMaxSounds) broken("number of sounds");
    std::vector<SoundEvent> sounds(n);
    for (SoundEvent& e : sounds) {
        const uint8_t kind = r.u8();
        if (kind > uint8_t(SoundEvent::Kind::Named)) broken("sound");
        e.kind = SoundEvent::Kind(kind);
        e.handle = r.i32(), e.set = r.i32(), e.number = r.i32();
        e.loop = flag(r), e.has_pos = flag(r), e.pos = vector(r);
        e.name = file_name(r);
    }
    return sounds;
}

Bytes pack_state(bool new_game, const Bytes& delta) {
    Bytes out{uint8_t(Message::State), uint8_t(new_game ? 1 : 0)};
    out.insert(out.end(), delta.begin(), delta.end());
    return out;
}

}  // namespace silver::coop
