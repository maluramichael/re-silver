// Raumgraph des ganzen Spiels (Meilenstein 8): alle Ausgänge aller Räume als Kanten, Erreichbarkeit vom
// Startraum verdante/davhouse aus. Hält fest, wie viel der Welt über Ausgänge allein erreichbar ist; der Rest
// braucht andere Wege (Weltkarte map.sct, Skript-Raumwechsel, Zwischensequenzen). Ausgabe dient docs/xp-build.md.
#include <cstdio>
#include <map>
#include <queue>
#include <set>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "assets/room_data.h"
#include "assets/room_pak.h"
#include "check.h"
#include "core/file.h"
#include "world/exits.h"
#include "world/room_walk.h"

using namespace silver;
using silver::test::check;

namespace {

ByteView view(const std::vector<uint8_t>& v) {
    return {v.data(), v.size()};
}

// Kanten "raum" -> Zielräume aus den Türflächen des Haupt-PAK jedes Raumordners.
std::map<std::string, std::set<std::string>> build_graph(const GameData& data, const LevelTable& levels,
                                                         size_t& failed) {
    std::map<std::string, std::set<std::string>> graph;
    for (const std::string& room : list_rooms(data)) {
        graph[room];
        try {
            std::vector<uint8_t> file = read_file(data.room_pak(room));
            RoomPak pak = parse_room_pak(view(file));
            RoomData rd = parse_room_data(pak);
            RoomWalkData w = parse_room_walk(rd.geometry);
            for (const RoomExit& e : room_exits(rd.geometry, w, levels))
                if (!e.target.empty()) graph[room].insert(e.target);
        } catch (const std::exception& e) {
            ++failed;
            std::printf("     %s: %s\n", room.c_str(), e.what());
        }
    }
    return graph;
}

}  // namespace

SILVER_TEST_DATA(world_graph_reachability) {
    GameData data(game_dir);
    LevelTable levels = load_level_table(data);
    size_t failed = 0;
    std::map<std::string, std::set<std::string>> graph = build_graph(data, levels, failed);
    check(failed == 0, "Raumgraph: alle Räume lesbar (" + std::to_string(failed) + " Fehler)");

    const std::string start = "verdante/davhouse";
    std::set<std::string> seen{start};
    std::queue<std::string> todo;
    todo.push(start);
    while (!todo.empty()) {
        std::string r = todo.front();
        todo.pop();
        for (const std::string& t : graph[r])
            if (seen.insert(t).second) todo.push(t);
    }

    // Je Gebiet: Räume mit PAK, davon erreichbar.
    std::map<std::string, std::pair<int, int>> zones;
    std::vector<std::string> unreachable;
    size_t edges = 0;
    for (const auto& kv : graph) {
        edges += kv.second.size();
        const std::string zone = kv.first.substr(0, kv.first.find('/'));
        ++zones[zone].first;
        if (seen.count(kv.first))
            ++zones[zone].second;
        else
            unreachable.push_back(kv.first);
    }
    std::printf("     %zu Räume, %zu Kanten, vom Start aus erreichbar: %zu\n", graph.size(), edges, seen.size());
    for (const auto& z : zones)
        std::printf("       %-9s %3d von %3d\n", z.first.c_str(), z.second.second, z.second.first);
    std::string list;
    for (size_t i = 0; i < unreachable.size(); ++i) list += (i ? ", " : "") + unreachable[i];
    std::printf("     nicht über Ausgänge erreichbar: %s\n", list.c_str());

    check(graph.count(start) == 1, "Startraum verdante/davhouse hat ein PAK");
    check(seen.size() > 1, "vom Startraum führt mindestens ein Ausgang weiter");
}
