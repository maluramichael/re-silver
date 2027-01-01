// Durchspiel-Lauf (Karte 3297, docs/durchspielen.md): vom neuen Spiel an in Spielreihenfolge mit dem Routenfahrer der
// Engine (engine/game/playthrough.h, auch hinter silver.exe -showcase). Die Route steht in
// tests/playthrough/<abschnitt>.route, nach jedem Abschnitt ein Spielstand nach .local/playthrough/<abschnitt>.sav,
// der gleich wieder geladen wird. Gekennzeichnete Hilfe nur, wo die Route "heal on" sagt (gezählt und ausgegeben).
//
//   silver_test.exe <spiel> playthrough
//   SILVER_PLAY_FROM=<abschnitt>   mit dem Spielstand des Abschnitts davor weitermachen
//   SILVER_PLAY_TO=<abschnitt>     danach aufhören
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <set>
#include <string>
#include <vector>

#include "platform/os.h"

#include "assets/game_data.h"
#include "check.h"
#include "core/file.h"
#include "core/log.h"
#include "game/combat.h"
#include "game/game_session.h"
#include "game/items_data.h"
#include "game/items_system.h"
#include "game/playthrough.h"
#include "game/shell_flow.h"
#include "game/story.h"
#include "gamedata/game_database.h"
#include "gfx/surface.h"
#include "script/vm.h"
#include "ui/showcase_banner.h"
#include "ui/ui_assets.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

namespace {

std::string num(long long n) {
    return std::to_string(n);
}

// Der Spielablauf hinter end_game wie in app/game_shell: Abspann-Bildschirm, dann Hauptmenü.
struct EndSink : MovieSink {
    ShellFlow flow;
    int completed = 0;
    EndSink() { flow.new_game(); }
    void game_completed() override {
        ++completed;
        flow.game_completed();
    }
};

// Spiel ohne Fenster samt Routenfahrer.
struct Run {
    const GameData& data;
    const GameDatabase db;
    ItemSystem items;
    EndSink credits;
    GameSession s;
    Playthrough route;

    explicit Run(const GameData& d)
        : data(d), db(load_game_database(d)), items(db, load_items_data(d)), s(d, sinks()), route(d, s, items) {}

    GameSession::Sinks sinks() {
        GameSession::Sinks out;
        out.items = &items;
        out.movie = &credits;
        return out;
    }
};

std::string route_text(const std::string& section) {
    const std::vector<uint8_t> bytes =
        read_file(std::string(SILVER_SOURCE_DIR) + "/tests/playthrough/" + section + ".route");
    return std::string(bytes.begin(), bytes.end());
}

std::string env(const char* name) {
    const char* v = std::getenv(name);
    return v ? v : "";
}

// Gezählte Heilungen je Lauf (docs/durchspielen.md, "Hilfen"). Die Grenze fällt auf, wenn der Kampf härter wird und die
// Heilung das verdecken würde.
constexpr int kMaxHelps = 55;  // measured: 40 at most, seeds 1 to 200 (card #5813)

}  // namespace

// Was das Schaufenster zeigt: Schritt n von allen, Zahl der Hilfen, gezeichnet oben rechts. Dazu die Spielstände im
// Speicher (ohne save_dir schreibt der Fahrer keine Datei).
SILVER_TEST_DATA(showcase_banner) {
    int total = 0;
    for (const std::string& section : playthrough_sections()) total += route_steps(route_text(section));
    check(playthrough_sections().size() == 34 && total > 300,
          "34 Abschnitte, " + num(total) + " Handlungen in den Routen");
    check(route_steps("# Kommentar\n\nnew\r\nwait 3  \n") == 2, "Kommentare und Leerzeilen zählen nicht");

    const GameData data(game_dir);
    Run r(data);
    std::vector<std::string> seen;
    int ticks = 0;
    r.route.print = [](const std::string&) {};
    r.route.on_tick = [&] {
        if (++ticks == 1) seen = r.route.status(total);
    };
    int loads = 0;
    r.route.before_load = [&] { ++loads; };
    const std::string first = playthrough_sections().front();
    const bool done = r.route.run(first, route_text(first));
    check(done && ticks > 100 && loads == 1,
          first + " mit Spielstand im Speicher, " + num(ticks) + " Takte " + r.route.error());
    check(seen.size() == 2 && seen[0].compare(0, 8, "Schritt ") == 0 &&
              seen[0].find("/" + num(total) + "  " + first + ": ") != std::string::npos && seen[1] == "Hilfen: 0",
          "Einblendung: " + (seen.empty() ? std::string("leer") : seen[0] + " | " + seen.back()));

    check(r.route.finished() == "fertig, Hilfen: 0", "Schlusszeile: " + r.route.finished());

    const ui::UiAssets assets(data);
    Surface screen(640, 480);
    screen.clear(rgb(255, 0, 255));
    const ui::Rect box = ui::draw_showcase_banner(screen, assets, seen);
    int text = 0, outside = 0;
    for (int y = 0; y < screen.height(); ++y)
        for (int x = 0; x < screen.width(); ++x) {
            const uint32_t c = screen.pixels()[size_t(y) * screen.width() + x];
            if (box.contains(x, y))
                text += c != rgb(0, 0, 0) && c != rgb(255, 0, 255) ? 1 : 0;
            else
                outside += c != rgb(255, 0, 255) ? 1 : 0;
        }
    check(box.right() == 640 && box.y == 0 && box.bottom() < 100 && text > 200 && outside == 0,
          "Kasten oben rechts mit Schrift (" + num(text) + " Pixel), sonst unverändert");
}

SILVER_TEST_DATA(playthrough) {
    const std::string repo = SILVER_SOURCE_DIR;
    const std::string out = repo + "/.local/playthrough";
    make_dirs(repo + "/.local");
    make_dirs(out);
    log_open(out + "/playthrough.log");

    const GameData data(game_dir);
    Run p(data);
    p.route.save_dir = out;
    const std::string seed = env("SILVER_PLAY_SEED");
    if (!seed.empty()) {  // eigener Ordner je Startwert, sonst überschreiben sich die Spielstände der Läufe
        p.s.set_seed(uint32_t(std::strtoul(seed.c_str(), nullptr, 10)));
        p.route.save_dir = out + "/seed" + seed;
        make_dirs(p.route.save_dir);
    }
    const std::string from = env("SILVER_PLAY_FROM"), to = env("SILVER_PLAY_TO");
    bool started = from.empty();
    std::string previous;
    for (const std::string& section : playthrough_sections()) {
        if (!started && from == section) {
            started = true;
            if (!previous.empty() && !p.route.load(previous)) return check(false, p.route.error());
        }
        previous = section;
        if (!started) continue;
        std::printf("   == Abschnitt %s\n", section.c_str());
        const bool ok = p.route.run(section, route_text(section));
        if (!p.route.failure().empty()) check(false, p.route.failure());
        check(ok, section + ": durchgespielt bis " + p.s.room().name + ", Takt " + num(p.s.ticks()) +
                      (ok ? "" : " (" + p.route.error() + ")"));
        if (!ok || to == section) break;
    }
    // Ohne SILVER_PLAY_TO geht der Lauf bis end_game (38) und von dort durch den Abspann ins Hauptmenü.
    if (to.empty()) {
        ShellFlow& flow = p.credits.flow;
        check(p.s.story().ended() && p.credits.completed == 1, "Spielende erreicht, Takt " + num(p.s.ticks()));
        check(flow.state() == ShellFlow::State::Credits, "Abspann läuft");
        flow.credits_finished();
        check(flow.state() == ShellFlow::State::MainMenu && !flow.in_game(), "nach dem Abspann im Hauptmenü");
    }
    for (const auto& kv : p.route.heals())
        std::printf("     Hilfe: %d-mal geheilt in %s\n", kv.second, kv.first.c_str());
    // Nichts gesetzt oder geschenkt, nur geheilt und gezählt (docs/durchspielen.md, Abschnitt "Hilfen").
    check(p.route.helps() <= kMaxHelps, "höchstens " + num(kMaxHelps) + " Heilungen, hier " + num(p.route.helps()));
    std::printf("     Skriptfunktionen ohne Umsetzung:");
    for (const auto& kv : p.s.unhandled_counts()) std::printf(" %u(x%llu)", kv.first, (unsigned long long)kv.second);
    std::printf("\n");
    check(p.s.vm().stats().aborted == 0, "kein Skriptabbruch im letzten Raum");
    log_open(out + "/playthrough-end.log");  // Protokoll schließen, spätere Fälle schreiben nicht hinein
}

namespace {

// More seeds locally: SILVER_PLAY_SEEDS=20, or a range 21-40 to share a long measurement between processes.
std::vector<uint32_t> play_seeds(const std::string& range) {
    const size_t dash = range.find('-');
    const bool part = dash != std::string::npos;
    const uint32_t from = part ? uint32_t(std::strtoul(range.c_str(), nullptr, 10)) : 1u;
    const uint32_t last = uint32_t(std::strtoul(range.c_str() + (part ? dash + 1 : 0), nullptr, 10));
    const uint32_t upto = range.empty() ? 10u : last;
    std::vector<uint32_t> seeds(upto >= from ? upto - from + 1 : 0);
    std::iota(seeds.begin(), seeds.end(), from);
    if (part) return seeds;
    // Karte 4085: bei 22 blockierten zwei Imps in gno/gotolift den Helden 12000 Takte in der Abwehr.
    // Cards 4087 and 4088: at 42 and 52 David died of the golems in the cellar of Gno.
    for (const uint32_t seed : {22u, 42u, 52u})
        if (upto < seed) seeds.push_back(seed);
    return seeds;
}

// SILVER_PLAY_SHARD=<i>/<n> keeps every n-th seed from the i-th on, so that tools/run_tests.py plays the seeds in n
// processes at once. Empty: all seeds. A malformed shard is an error, not a green run. A shard may keep no seed: the
// runner always starts n shards and does not know how many seeds SILVER_PLAY_SEEDS names.
bool keep_shard(std::vector<uint32_t>& seeds, const std::string& shard) {
    if (shard.empty()) return true;
    // strtoul alone would also take "/7" (no digits: 0), " 1/7" and "+1/7".
    const auto digit = [](const char* p) { return *p >= '0' && *p <= '9'; };
    if (!digit(shard.c_str())) return false;
    char* end = nullptr;
    const unsigned long index = std::strtoul(shard.c_str(), &end, 10);
    const unsigned long count = *end == '/' && digit(end + 1) ? std::strtoul(end + 1, &end, 10) : 0;
    if (*end != '\0' || count == 0 || index >= count) return false;
    std::vector<uint32_t> kept;
    for (size_t i = index; i < seeds.size(); i += count) kept.push_back(seeds[i]);
    seeds = kept;
    return true;
}

}  // namespace

// Each shard alone stays green, also one without a seed, so only this case notices shards that together drop or
// repeat a seed, and a malformed SILVER_PLAY_SHARD that would still play something.
SILVER_TEST(playthrough_shards_cover_every_seed) {
    // Also fewer seeds than shards: SILVER_PLAY_SEEDS=60-62 are 3 seeds, 2 are 1, 2, 22, 42 and 52.
    for (const char* range : {"", "60-62", "2"}) {
        const std::vector<uint32_t> listed = play_seeds(range);
        for (size_t count = 1; count <= listed.size() + 8; ++count) {
            std::multiset<uint32_t> played;
            for (size_t index = 0; index < count; ++index) {
                std::vector<uint32_t> seeds = listed;
                check(keep_shard(seeds, num(index) + "/" + num(count)), "shard " + num(index) + "/" + num(count));
                played.insert(seeds.begin(), seeds.end());
            }
            check(played == std::multiset<uint32_t>(listed.begin(), listed.end()),
                  "every seed of '" + std::string(range) + "' once in " + num(count) + " shards");
        }
    }
    const std::vector<uint32_t> all = play_seeds("");
    std::vector<uint32_t> seeds = all;
    check(keep_shard(seeds, "") && seeds == all, "no shard: all seeds");
    for (const char* shard : {"/7", " 1/7", "+1/7", "-1/7", "1/+7", "1/ 7", "1", "1/", "1/7x", "7/7", "0/0", "x"}) {
        seeds = all;
        check(!keep_shard(seeds, shard), std::string("malformed shard ") + shard);
    }
    seeds = all;
    check(keep_shard(seeds, num(all.size()) + "/" + num(all.size() + 1)) && seeds.empty(), "a shard without a seed");
}

// Der ganze Lauf mit den Startwerten 1 bis 10, 22, 42 und 52 des Zufalls (docs/durchspielen.md, silver.exe
// -autopilot-seed): er hängt nicht an einem einzigen Würfelverlauf. Spielstände im Speicher, Ende im Abspann, Heilungen
// gezählt. Ein Lauf braucht rund 20 Sekunden. Mit gesetztem SILVER_PLAY_SEED wählt der Aufrufer den Startwert selbst
// (Test playthrough), dann entfällt dieser hier.
SILVER_TEST_DATA(playthrough_seeds) {
    if (!env("SILVER_PLAY_SEED").empty()) return;
    std::vector<uint32_t> seeds = play_seeds(env("SILVER_PLAY_SEEDS"));
    // Shards may keep no seed, so without this a range like 5-3 would be green in every shard.
    if (seeds.empty()) return check(false, "SILVER_PLAY_SEEDS=" + env("SILVER_PLAY_SEEDS") + " names no seed");
    if (!keep_shard(seeds, env("SILVER_PLAY_SHARD")))
        return check(false, "SILVER_PLAY_SHARD=" + env("SILVER_PLAY_SHARD") + " is not <i>/<n> with i < n");
    const GameData data(game_dir);
    for (const uint32_t seed : seeds) {
        Run p(data);
        p.s.set_seed(seed);
        p.route.print = [](const std::string&) {};
        std::string failure;
        for (const std::string& section : playthrough_sections())
            if (failure.empty() && !p.route.run(section, route_text(section)))
                failure = p.route.failure().empty() ? section + ": " + p.route.error() : p.route.failure();
        const bool ended = p.s.story().ended() && p.credits.completed == 1;
        std::printf("   Startwert %u: Takt %lld, Hilfen %d%s\n", seed, (long long)p.s.ticks(), p.route.helps(),
                    failure.empty() ? "" : (", " + failure).c_str());
        check(failure.empty() && ended && p.route.helps() <= kMaxHelps,
              "Startwert " + num(seed) + ": bis zum Abspann, Takt " + num(p.s.ticks()) + ", Hilfen " +
                  num(p.route.helps()) + (failure.empty() ? "" : ", " + failure));
    }
}

// Karte 3983: Ein Lauf ab dem Spielstand eines Abschnitts verläuft wie der volle (docs/durchspielen.md,
// -autopilot-from): derselbe Takt und derselbe Raum am Ende jedes weiteren Abschnitts, und der Spielstand dahinter ist
// byteweise gleich. Vorher fehlte dem Fahrer nach dem Laden der Takt- und Ausweichzustand, 06_keller endete 47 Takte
// früher.
SILVER_TEST_DATA(playthrough_resume_equals_full) {
    const std::string dir = std::string(SILVER_SOURCE_DIR) + "/.local/playthrough-resume";
    make_dirs(std::string(SILVER_SOURCE_DIR) + "/.local");
    make_dirs(dir);
    const GameData data(game_dir);
    const std::vector<std::string>& sections = playthrough_sections();
    constexpr size_t kFrom = 3, kTo = 5;  // ab 04_gno weiter über 05_bibliothek bis 06_keller

    struct End {
        long long tick;
        std::string room;
    };
    std::vector<End> full;
    {
        Run a(data);
        a.route.print = [](const std::string&) {};
        a.route.save_dir = dir;
        for (size_t i = 0; i <= kTo; ++i) {
            if (!a.route.run(sections[i], route_text(sections[i]))) return check(false, a.route.error());
            full.push_back({a.s.ticks(), a.s.room().name});
        }
    }
    Run b(data);
    b.route.print = [](const std::string&) {};
    b.route.save_dir = dir;
    if (!b.route.load(sections[kFrom])) return check(false, b.route.error());
    check(b.s.ticks() == full[kFrom].tick, "Stand von " + sections[kFrom] + " geladen, Takt " + num(b.s.ticks()));
    for (size_t i = kFrom + 1; i <= kTo; ++i) {
        const bool ok = b.route.run(sections[i], route_text(sections[i]));
        check(ok, sections[i] + " ab dem Spielstand gespielt " + b.route.error());
        check(b.s.ticks() == full[i].tick && b.s.room().name == full[i].room,
              sections[i] + ": Takt " + num(b.s.ticks()) + " statt " + num(full[i].tick) + " im vollen Lauf");
    }
}

// Card 5611: with the Russian data, seed 5, a plague man next to David broke off every blow at the golem for 6000
// ticks. Here the target never loses life (sparring type) and a second foe, too strong to count as an imp, stands
// behind David: he leaves it alone at first and strikes it once the target has been unharmed for 600 ticks.
SILVER_TEST_DATA(playthrough_attack_stalled) {
    const GameData data(game_dir);
    Run r(data);
    r.route.print = [](const std::string&) {};
    r.s.start_in("gno/boilarea", -1, 2);  // state 2: without the door scene of the first visit
    for (int i = 0; i < 5; ++i) r.s.tick();
    CombatSystem* cs = r.s.combat();
    const Actor david = *r.s.primary_actor();
    const auto spawn = [&](float distance, int32_t type) {
        constexpr int32_t kGrunt = 156;  // chartemp.sct: "fsgrunt"
        const float yaw = david.yaw * 3.14159265f / 180.0f;
        const Vec3 at = david.position + Vec3{std::sin(yaw) * distance, 0, std::cos(yaw) * distance};
        const int32_t h = cs->spawn_enemy(kGrunt, 0, at, 0);
        int32_t result = 0;
        const int32_t still[] = {h, -1}, set_type[] = {h, type};
        cs->script_call(1, still, 2, result);
        cs->script_call(15, set_type, 2, result);
        return h;
    };
    spawn(100, kTypeFoe | kTypeSparring);
    const int32_t other = spawn(-190, kTypeFoe);
    const int hp = r.s.actor(other)->hp;
    check(hp > 5, "the foe behind David is no imp, life " + num(hp));
    const auto alive = [&] {
        const Actor* a = r.s.actor(other);
        return a && !a->dead;
    };
    r.route.run("early", "attack fsgrunt 590");
    check(alive() && r.s.actor(other)->hp == hp, "590 ticks: only the target is struck");
    r.route.run("late", "attack fsgrunt 1500");
    check(!alive(), "after 600 ticks without effect the foe in reach is struck first");
}

// Card 5790: while foes keep the exit shut, the hero turns to the wounded one in reach, not to a nearer one in full
// health. Neither loses life (sparring type), so only the choice of the target counts.
SILVER_TEST_DATA(playthrough_weakest_first) {
    const GameData data(game_dir);
    Run r(data);
    r.route.print = [](const std::string&) {};
    r.s.start_in("gno/boilarea", -1, 2);  // state 2: without the door scene of the first visit
    for (int i = 0; i < 5; ++i) r.s.tick();
    CombatSystem* cs = r.s.combat();
    const Actor david = *r.s.primary_actor();
    const auto spawn = [&](float angle, float distance) {
        constexpr int32_t kGrunt = 156;  // chartemp.sct: "fsgrunt"
        const float yaw = (david.yaw + angle) * 3.14159265f / 180.0f;
        const Vec3 at = david.position + Vec3{std::sin(yaw) * distance, 0, std::cos(yaw) * distance};
        const int32_t h = cs->spawn_enemy(kGrunt, 0, at, 0);
        int32_t result = 0;
        const int32_t still[] = {h, -1}, set_type[] = {h, kTypeFoe | kTypeSparring};
        cs->script_call(1, still, 2, result);
        cs->script_call(15, set_type, 2, result);
        return h;
    };
    const int32_t healthy = spawn(0, 90), wounded = spawn(180, 120);
    r.s.actor_mut(wounded)->hp = 9;
    int ticks = 0;
    float turned = 0;  // degrees away from the healthy foe
    r.route.on_tick = [&] {
        if (++ticks != 200) return;
        turned = std::fabs(std::remainder(r.s.primary_actor()->yaw - david.yaw, 360.0f));
        for (const int32_t h : {healthy, wounded}) r.s.actor_mut(h)->gone = true;  // the exit opens
    };
    const bool left = r.route.run("exit", "exit " + num(r.s.room().exits.front().exit));
    check(left && turned > 135, "David faces the wounded foe behind him, turned by " + num(int(turned)) + " degrees");
}
