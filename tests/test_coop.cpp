// Co-op (engine/coop, engine/net, engine/game/party.cpp and mirror.cpp, docs/coop.md): two sessions over a real
// connection to this computer. The host plays, the guest only orders and shows.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "assets/game_data.h"
#include "check.h"
#include "coop/delta.h"
#include "coop/guest.h"
#include "coop/host.h"
#include "coop/protocol.h"
#include "coop/sound_tap.h"
#include "game/combat.h"
#include "game/dialog_runner.h"
#include "game/game_session.h"
#include "game/items_system.h"
#include "game/mirror.h"
#include "game/savegame.h"
#include "game/story.h"
#include "gamedata/game_database.h"
#include "net/lan.h"
#include "net/tcp.h"
#include "platform/clock.h"
#include "script/game_vars.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;
using silver::test::wait_doors;

namespace {

constexpr bool kRun = true, kWalk = false, kAlone = false, kEquipped = true;
constexpr int32_t kGrunt = 156;  // chartemp.sct, as in test_combat.cpp

float dist_xz(const Vec3& a, const Vec3& b) {
    return std::hypot(a.x - b.x, a.z - b.z);
}

bool throws(const std::function<void()>& f) {
    try {
        f();
    } catch (const std::exception&) {
        return true;
    }
    return false;
}

bool wait_for(const std::function<bool()>& done, double seconds = 5) {
    const double until = now_seconds() + seconds;
    while (!done()) {
        if (now_seconds() > until) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
}

struct Files {
    explicit Files(const std::string& dir) : data(dir), db(load_game_database(data)), items(load_items_data(data)) {}
    GameData data;
    GameDatabase db;
    ItemsData items;
};

struct Player {
    explicit Player(const Files& f) : items(f.db, f.items), tap(nullptr), s(f.data, sinks(items, tap)) {}
    static GameSession::Sinks sinks(ItemSystem& i, coop::SoundTap& t) {
        GameSession::Sinks k;
        k.items = &i;
        k.audio = &t;
        return k;
    }
    ItemSystem items;
    coop::SoundTap tap;
    GameSession s;
};

// Host and guest in one process, the bytes go through TCP.
struct Pair {
    // state 2: the story of the room is over, nobody holds the heroes
    Pair(const Files& f, const std::string& room, int state = 2) : host_side(f), guest_side(f) {
        host_side.items.new_game();
        host_side.s.start_in(room, -1, state);
        if (state == 2) wait_doors(host_side.s);
        std::string error;
        host = coop::Host::open("Host", 0, 0, error);
        if (!host) throw std::runtime_error("host: " + error);
        guest = join("Guest");
        // The welcome takes a few round trips of real time. Without the wait a fast computer has played all ticks of a
        // case before the guest has a hero.
        const bool welcome = guest && wait_for([&] {
                                 host->receive(nullptr, false, now_seconds());
                                 guest->update(now_seconds());
                                 return guest->player() > 0 || guest->ended() != coop::Guest::End::None;
                             });
        if (!welcome || guest->player() == 0) throw std::runtime_error("the guest was not let in: " + error);
    }
    std::unique_ptr<coop::Guest> join(const std::string& name, uint32_t version = coop::kProtocolVersion) const {
        std::string error;
        coop::Hello hello;
        hello.version = version;
        hello.name = name;
        hello.figure = 1;
        return coop::Guest::join({"127.0.0.1", host->port()}, hello, now_seconds(), error);
    }
    // One tick of the host, then the guest shows it.
    void step(bool running = true) {
        const double now = now_seconds();
        host->receive(&host_side.s, running, now);
        if (running) host_side.s.tick();
        host_side.tap.record(host->guests() > 0);
        host->send(host_side.s, host_side.tap.take(), running, now);
        const double until = now + 2;
        while (guest && guest->ended() == coop::Guest::End::None) {
            guest->update(now_seconds());
            if (const auto p = guest->take_state())
                show_mirror(guest_side.s, {p->state.data(), p->state.size()}, guest->player());
            const bool there = guest_side.s.has_room() && guest_side.s.ticks() == host_side.s.ticks();
            if (there || !guest->player() || !host_side.s.has_room() || now_seconds() > until) break;
        }
    }
    bool steps_until(const std::function<bool()>& done, int ticks) {
        for (int i = 0; i < ticks && !done(); ++i) step();
        return done();
    }
    void order(const Command& c) const { guest->order(c); }
    const Actor* hero() const { return host_side.s.guest(1); }

    Player host_side, guest_side;
    std::unique_ptr<coop::Host> host;
    std::unique_ptr<coop::Guest> guest;
};

// Everything that can be seen, without what each side has of its own (the hero he leads, the view).
bool same_world(const GameSession& a, const GameSession& b) {
    if (a.ticks() != b.ticks() || a.room().name != b.room().name || a.actors().size() != b.actors().size())
        return false;
    return std::equal(a.actors().begin(), a.actors().end(), b.actors().begin(), [](const auto& x, const auto& y) {
        const Actor &m = x.second, &n = y.second;
        return m.handle == n.handle && dist_xz(m.position, n.position) == 0 && m.yaw == n.yaw && m.hp == n.hp &&
               m.mp == n.mp && m.dead == n.dead && m.anim == n.anim && m.frame == n.frame && m.player == n.player;
    });
}

// An open exit the first hero does not stand at.
const RoomExit* far_exit(const GameSession& s) {
    for (const RoomExit& e : s.room().exits)
        if (!s.exit_blocked(e.exit) && !e.target.empty() && dist_xz(e.walk_to, s.primary_actor()->position) > 800 &&
            s.room().mesh.find_path(s.primary_actor()->position, e.walk_to).found)
            return &e;
    return nullptr;
}

}  // namespace

SILVER_TEST(coop_delta_round_trip) {
    coop::Bytes before;
    uint32_t x = 1;
    for (int i = 0; i < 100000; ++i) x = x * 1664525u + 1013904223u, before.push_back(uint8_t(x >> 24));
    coop::Bytes after = before;
    after[5000] ^= 1;
    after.insert(after.begin() + 30000, {1, 2, 3, 4, 5});
    after.erase(after.begin() + 60000, after.begin() + 60100);
    after.push_back(7);
    const coop::Bytes delta = coop::delta_encode(before, after);
    check(coop::delta_decode(before, delta, after.size()) == after, "a changed state comes out as it went in");
    check(delta.size() < 200, "and costs little: " + std::to_string(delta.size()));
    check(coop::delta_decode({}, coop::delta_encode({}, before), before.size()) == before, "the first state as well");
    check(coop::delta_decode(before, coop::delta_encode(before, {}), 10).empty(), "an empty one too");
    check(throws([&] { (void)coop::delta_decode(before, delta, after.size() - 1); }), "too large is refused");
    int refused = 0;
    for (size_t i = 0; i < delta.size(); ++i) {
        coop::Bytes cut(delta.begin(), delta.begin() + std::ptrdiff_t(i)), wrong = delta;
        wrong[i] ^= 0xff;
        refused += throws([&] { (void)coop::delta_decode(before, cut, 1 << 20); }) ? 1 : 0;
        try {
            check(coop::delta_decode(before, wrong, 1 << 20).size() <= 1 << 20, "a wrong byte stays inside");
        } catch (const std::exception&) {
            continue;  // refused is as good
        }
    }
    check(refused == int(delta.size()), "every cut-off delta is refused");
}

SILVER_TEST(coop_messages_are_checked) {
    Command walk = Command::move_dir({3, 0, 4}, kRun);
    walk.player = 2;
    const coop::Bytes good = coop::pack_orders({walk, Command::about_item(Command::Kind::GiveItem, 7, 9)});
    const auto orders = [](const coop::Bytes& b) {
        ByteReader r({b.data(), b.size()});
        r.skip(1);
        return coop::read_orders(r);
    };
    const std::vector<Command> back = orders(good);
    check(back.size() == 2 && back[1].item == 7 && back[1].target_actor == 9 && back[0].run, "orders arrive");
    check(std::fabs(std::hypot(back[0].direction.x, back[0].direction.z) - 1.0f) < 0.001f, "nobody runs too fast");
    check(back[0].player == 0, "a guest does not say who he is");
    walk.direction.x = std::numeric_limits<float>::quiet_NaN();
    check(throws([&] { orders(coop::pack_orders({walk})); }), "no NaN");
    coop::Bytes bad = good;
    bad[2] = 200;
    check(throws([&] { orders(bad); }), "no unknown order");
    bad = good, bad.push_back(0);
    check(throws([&] { orders(bad); }), "nothing behind the orders");
    for (size_t n = 1; n < good.size(); ++n)
        check(throws([&] { orders(coop::Bytes(good.begin(), good.begin() + std::ptrdiff_t(n))); }), "none cut off");

    const auto sounds = [](const std::string& name) {
        coop::SoundEvent e;
        e.kind = coop::SoundEvent::Kind::File;
        e.name = name;
        const coop::Bytes b = coop::pack_sounds({e});
        ByteReader r({b.data(), b.size()});
        r.skip(1);
        return coop::read_sounds(r);
    };
    check(sounds("speech/a.wav").at(0).name == "speech/a.wav", "a sound of the game");
    for (const char* path : {"../secret", "C:/a.wav", "/etc/a", "\\\\host\\a.wav"})
        check(throws([&] { sounds(path); }), std::string("no file outside of the game: ") + path);
}

SILVER_TEST(coop_found_in_the_network) {
    std::string error;
    // A port of its own, so that a game running on this computer does not disturb.
    std::unique_ptr<net::UdpSocket> probe = net::UdpSocket::open(0, error);
    check(probe != nullptr, "UDP: " + error);
    if (!probe) return;
    const uint16_t port = probe->port();
    probe.reset();  // the host needs the port
    const std::unique_ptr<net::LanHost> host = net::LanHost::open(port, error);
    const std::unique_ptr<net::LanSearch> search = net::LanSearch::open(port, error);
    check(host && search, "sockets: " + error);
    if (!host || !search) return;
    net::LanGame game;
    game.port = 1234, game.version = 5, game.players = 1, game.max_players = 3;
    game.name = "Host\n", game.place = "gno/boilarea";
    check(wait_for([&] {
              search->update(now_seconds());
              host->update(game);
              return !search->games().empty();
          }),
          "the game is found");
    const net::LanGame found = search->games().at(0);
    check(found.name == "Host" && found.port == 1234 && found.place == "gno/boilarea" && found.version == 5 &&
              found.ip == net::kThisComputer,
          "with name, room and address");
    search->update(now_seconds() + 60);
    check(search->games().empty(), "and forgotten when it does not answer any more");
}

SILVER_TEST(coop_refuses_strangers) {
    std::string error;
    const std::unique_ptr<coop::Host> host = coop::Host::open("Host", 0, 0, error);
    check(host != nullptr, "host: " + error);
    const auto join = [&](uint32_t version) {
        coop::Hello hello;
        hello.version = version, hello.name = "Guest";
        return coop::Guest::join({"127.0.0.1", host->port()}, hello, now_seconds(), error);
    };
    const auto settle = [&](coop::Guest& g) {
        wait_for([&] {
            host->receive(nullptr, false, now_seconds());
            g.update(now_seconds());
            return g.player() || g.ended() != coop::Guest::End::None;
        });
    };
    const auto old = join(coop::kProtocolVersion + 1);
    settle(*old);
    check(old->ended() == coop::Guest::End::Version, "another version");
    // One after the other: the host greets in the order in which the connections arrive.
    const auto a = join(coop::kProtocolVersion);
    settle(*a);
    const auto b = join(coop::kProtocolVersion);
    settle(*b);
    const auto c = join(coop::kProtocolVersion);
    settle(*c);
    check(a->player() == 1 && b->player() == 2 && c->ended() == coop::Guest::End::Full, "two guests and no more");

    // Somebody who talks nonsense is thrown out, the others stay.
    const std::unique_ptr<net::TcpLink> stranger =
        net::tcp_connect("127.0.0.1", host->port(), coop::kMaxGuestMessage, error);
    stranger->send({1, 2, 3});
    net::Bytes answer;
    check(wait_for([&] {
              host->receive(nullptr, false, now_seconds());
              stranger->receive(answer);
              return !stranger->is_open();
          }),
          "nonsense ends the connection");
    check(host->guests() == 2, "the others play on");
    check(wait_for([&] {
              host->receive(nullptr, false, now_seconds() + coop::kSilence + 1);
              return host->guests() == 0;
          }),
          "who is silent is gone");
}

SILVER_TEST_DATA(coop_two_players_in_one_room) {
    const Files files(game_dir);
    Pair p(files, "gno/boilarea");
    GameSession& h = p.host_side.s;
    const int32_t david_handle = h.primary_actor()->handle;
    GameSession& g = p.guest_side.s;
    check(p.steps_until([&] { return p.hero() != nullptr && g.guest(1); }, 100), "the guest gets a hero");
    check(p.hero()->id == "hchiaro" && h.own_heroes() == 1 && h.party().size() == 2, "his figure, beside the party");
    check(g.primary_actor() && g.primary_actor()->player == 1 && h.primary_actor()->handle == david_handle,
          "each side leads his own hero");
    check(same_world(h, g), "both see the same");

    // He walks, David stays.
    const Vec3 from = p.hero()->position, david = h.primary_actor()->position;
    p.order(Command::move_to(from + Vec3{200, 0, 200}, kWalk));
    for (int i = 0; i < 60; ++i) p.step();
    check(dist_xz(p.hero()->position, from) > 100 && dist_xz(h.primary_actor()->position, david) < 1,
          "the guest walks, David stays");
    check(dist_xz(g.guest(1)->position, p.hero()->position) < 0.01f, "the guest sees it");
    h.submit(Command::move_to(david + Vec3{-100, 0, 100}, kWalk));
    const Vec3 guest_at = p.hero()->position;
    for (int i = 0; i < 40; ++i) p.step();
    check(dist_xz(p.hero()->position, guest_at) < 1, "and he does not run after the host");

    // Orders which are not his.
    p.order(Command::select_hero(1, kAlone));
    p.order(Command::simple(Command::Kind::CycleHero));
    p.order(Command::talk(david_handle));
    for (int i = 0; i < 5; ++i) p.step();
    check(h.primary_actor()->handle == david_handle && !h.dialog().active(), "the story belongs to the host");
    const int32_t sword = p.host_side.items.give("david", 16);
    p.order(Command::about_item(Command::Kind::DropItem, sword));
    p.order(Command::about_item(Command::Kind::GiveItem, sword, p.hero()->handle));
    for (int i = 0; i < 5; ++i) p.step();
    check(p.host_side.items.state().find(sword)->owner == "david", "and so does the bag of David");
    p.host_side.items.give("guest1", 16, 1, kEquipped);
    p.step();
    check(p.guest_side.items.equipped("guest1", EquipSlot::Weapon) != nullptr, "the guest sees his own");

    // He fights.
    const Vec3 at = p.hero()->position + Vec3{120, 0, 0};
    const int32_t foe = h.combat()->spawn_enemy(kGrunt, 0, at, 0);
    check(foe != 0, "a foe");
    check(p.steps_until(
              [&] {
                  const Actor* f = h.actor(foe);
                  if (!f || f->dead || p.hero()->dead) return true;
                  if (h.ticks() % 10 == 0) p.order(Command::act(Command::Action::Slash, foe));
                  return false;
              },
              2400),
          "somebody falls");
    check(!h.actor(foe) || h.actor(foe)->dead, "it is the foe");
    check(same_world(h, g), "still the same on both sides");
}

SILVER_TEST_DATA(coop_leaving_together) {
    const Files files(game_dir);
    Pair p(files, "gno/screen5");
    GameSession& h = p.host_side.s;
    GameSession& g = p.guest_side.s;
    check(p.steps_until([&] { return g.guest(1) != nullptr; }, 100), "the guest is there");
    const RoomExit* e = far_exit(h);
    check(e != nullptr, "an open exit");
    if (!e) return;
    const std::string first = h.room().name;
    const int exit = e->exit;
    p.order(Command::use_exit(exit, kRun));
    check(p.steps_until([&] { return h.waiting_exit() == exit; }, 900), "the guest waits at the exit");
    check(h.room().name == first && g.waiting_exit() == exit, "the room stays, both know it");
    h.submit(Command::use_exit(exit, kRun));
    check(p.steps_until([&] { return h.room().name != first; }, 900), "the host comes, and off they go");
    p.step();
    check(g.room().name == h.room().name && p.hero() && g.guest(1), "together into the next room");
    for (int i = 0; i < 100; ++i) p.step();
    check(same_world(h, g), "and on it goes: " + h.room().name);
}

SILVER_TEST_DATA(coop_guest_leaves_and_saves) {
    const Files files(game_dir);
    Pair p(files, "gno/boilarea");
    GameSession& h = p.host_side.s;
    check(p.steps_until([&] { return p.hero() != nullptr; }, 100), "the guest is there");
    const int32_t apple = p.host_side.items.give("guest1", 40);
    // A savegame of the host has no guest in it once it is loaded, and nothing is lost.
    check(can_save(h), "the host can save");
    const std::vector<uint8_t> state = save_session(h);
    Player other(files);
    load_session(other.s, {state.data(), state.size()});
    check(other.s.party().size() == 1 && !other.s.guest(1), "loaded without the guest");
    check(other.items.state().find(apple)->owner == "david", "David has his things");

    // The hero of a guest gets up again, the game goes on meanwhile.
    const int32_t foe = h.combat()->spawn_enemy(kGrunt, 0, h.primary_actor()->position + Vec3{2000, 0, 0}, 0);
    DamageInfo blow;
    blow.amount = 100000;
    h.combat()->take_damage(p.hero()->handle, blow);
    p.step();
    const bool fell = p.hero()->dead || h.combat()->downed(p.hero()->handle);
    check(fell && !h.combat()->party_dead(), "the guest falls, the party lives");
    h.combat()->take_damage(foe, blow);
    check(p.steps_until([&] { return p.hero() && !p.hero()->dead && !h.combat()->downed(p.hero()->handle); }, 400),
          "and gets up again");

    // Paused: nothing moves, but the connection holds.
    const int64_t before = h.ticks();
    for (int i = 0; i < 20; ++i) p.step(false);
    check(wait_for([&] {
              p.step(false);
              return !p.guest->host_running();
          }),
          "the guest knows that the host has paused");
    check(h.ticks() == before && p.guest->ended() == coop::Guest::End::None, "nothing else happens");

    p.guest.reset();
    check(p.steps_until([&] { return h.party().size() == 1; }, 400), "he leaves");
    check(p.host_side.items.state().find(apple)->owner == "david", "and David keeps his things");
    p.guest = p.join("Again");
    check(p.steps_until([&] { return p.hero() != nullptr; }, 400), "and he can come back");
    p.host.reset();
    check(wait_for([&] {
              p.guest->update(now_seconds());
              return p.guest->ended() == coop::Guest::End::Lost;
          }),
          "without the host it is over");
}

// The guest shows a dialog of the host line by line and cannot skip a line.
SILVER_TEST_DATA(coop_dialog_is_seen_by_both) {
    const Files files(game_dir);
    Pair p(files, "gno/boilintr", 0);
    const DialogRunner &h = p.host_side.s.dialog(), &g = p.guest_side.s.dialog();
    check(p.steps_until([&] { return h.phase() == DialogPhase::Line; }, 400), "a dialog begins");
    const std::string first = h.line() ? h.line()->name : "";
    for (int i = 0; i < 10; ++i) p.order(Command::simple(Command::Kind::DialogNext)), p.step();
    check(h.line() && h.line()->name == first, "a guest does not skip a line: " + first);
    int lines = 0, different = 0;
    std::string last;
    for (int i = 0; i < 1500 && h.active(); ++i) {
        if (i % 5 == 0) p.host_side.s.submit(Command::simple(Command::Kind::DialogNext));
        p.step();
        const std::string host = h.line() ? h.line()->name : "", guest = g.line() ? g.line()->name : "";
        different += host != guest || h.phase() != g.phase() ? 1 : 0;
        if (host != last) last = host, ++lines;
    }
    check(!h.active() && !g.active() && lines > 5, std::to_string(lines) + " lines until the end");
    check(different == 0, "both see the same line at any time");
}

SILVER_TEST_DATA(coop_cost_of_a_state) {
    const Files files(game_dir);
    Pair p(files, "gno/boilarea");
    GameSession& h = p.host_side.s;
    check(p.steps_until([&] { return p.guest_side.s.guest(1) != nullptr; }, 100), "the guest is there");
    h.submit(Command::move_to(h.primary_actor()->position + Vec3{300, 0, 300}, true));
    size_t sum = 0, most = 0;
    for (int i = 0; i < 200; ++i) {
        p.step();
        sum += p.host->delta_size(), most = std::max(most, p.host->delta_size());
    }
    const double before = now_seconds();
    std::vector<uint8_t> state;
    for (int i = 0; i < 20; ++i) state = mirror_session(h);
    const double saved = now_seconds();
    for (int i = 0; i < 20; ++i) show_mirror(p.guest_side.s, {state.data(), state.size()}, 1);
    const double shown = now_seconds();
    const std::string cost = std::to_string(p.host->state_size()) + " bytes, " + std::to_string(sum / 200) +
                             " sent per tick, at most " + std::to_string(most) + ", " +
                             std::to_string((saved - before) * 50) + " ms to write, " +
                             std::to_string((shown - saved) * 50) + " ms to show";
    check(sum / 200 < 8000, "a tick costs little: " + cost);
    std::printf("    %s\n", cost.c_str());
}
