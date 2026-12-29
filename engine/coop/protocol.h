#pragma once
// Messages between the host and his guests (docs/coop.md). First byte: Message. Nothing in them is trusted: the
// readers throw std::exception on anything broken, and the connection ends.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "core/vec3.h"
#include "game/command.h"

namespace silver::coop {

using Bytes = std::vector<uint8_t>;

// Raise it with every change of a message or of the state (kSessionStateVersion and the versions inside it): both
// sides need the same one.
constexpr uint32_t kProtocolVersion = 1;
constexpr uint16_t kGamePort = 28840;    // TCP
constexpr uint16_t kSearchPort = 28841;  // UDP, search in the home network
constexpr int kMaxGuests = 2;
constexpr size_t kMaxName = 16;
constexpr size_t kMaxOrders = 32;               // in one message
constexpr size_t kMaxGuestMessage = 16 * 1024;  // to the host
constexpr size_t kMaxState = 4u << 20;          // to a guest
constexpr double kAliveEvery = 1.0;             // seconds between signs of life
constexpr double kSilence = 20.0;               // after that the other side counts as gone (a slow computer loads long)

enum class Message : uint8_t {
    Hello = 1,  // guest: version, name, figure
    Welcome,    // host: number of the player
    Refused,    // host: Refusal
    Alive,      // both; the host says whether his game stands still
    Orders,     // guest: commands
    State,      // host: does a new game begin here (or another one was loaded), delta against the state before
    Sounds,     // host: what was to be heard
};

enum class Refusal : uint8_t { Version = 1, Full };

// Figures a guest can take: the companions of the story, in the order of their portraits.
struct Figure {
    const char* id;      // for GameSession::create_actor
    const char* folder;  // in chars/, for ui::hero_portrait
    const char* name;
};
constexpr std::array<Figure, 5> kFigures = {{{"hcagen", "cagen", "Cagen"},
                                             {"hchiaro", "chiaro", "Chiaro"},
                                             {"hvivienne", "vivienne", "Vivienne"},
                                             {"hjug", "jug", "Jug"},
                                             {"hsekune", "sekune", "Sekune"}}};

struct Hello {
    uint32_t version = kProtocolVersion;
    std::string name;
    uint8_t figure = 0;
};

// One call of game::AudioSink.
struct SoundEvent {
    enum class Kind : uint8_t { Set, File, Stop, Volume, Music, StopRoom, Speech, Named };
    Kind kind = Kind::Set;
    int32_t handle = 0, set = 0, number = 0;  // number: volume as well
    bool loop = false, has_pos = false;
    Vec3 pos;
    std::string name;
};

Bytes pack_hello(const Hello& hello);
Hello read_hello(ByteReader& r);               // behind the first byte, as all of these
Bytes pack_byte(Message kind, uint8_t value);  // Welcome, Refused, Alive
Bytes pack_orders(const std::vector<game::Command>& orders);
std::vector<game::Command> read_orders(ByteReader& r);
Bytes pack_sounds(const std::vector<SoundEvent>& sounds);
std::vector<SoundEvent> read_sounds(ByteReader& r);
Bytes pack_state(bool new_game, const Bytes& delta);

}  // namespace silver::coop
