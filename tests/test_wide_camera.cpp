// Breitbild der Aufnahme (engine/game/wide_camera.h) und die vergrößerte Szene (RoomScene::draw mit zoom).
#include <cstdint>
#include <string>
#include <vector>

#include "assets/game_data.h"
#include "assets/room_data.h"
#include "assets/room_pak.h"
#include "check.h"
#include "core/file.h"
#include "game/settings.h"
#include "game/wide_camera.h"
#include "gfx/surface.h"
#include "scene/room_scene.h"

using namespace silver;
using namespace silver::game;
using silver::test::check;

SILVER_TEST(wide_camera_play) {
    check(play_view_width(640, 854) == 640 && play_view_width(800, 854) == 800 && play_view_width(960, 854) == 854 &&
              play_view_width(960, 768) == 768 && play_view_width(960, 640) == 640,
          "Spielbreite: so weit der Hintergrund reicht, nie schmaler als 640");
    Settings s;
    check(s.view_max_width() == 640, "Vorgabe 4:3");
    s.aspect = Settings::Aspect::Wide16x9;
    check(s.view_max_width() == 854, "16:9");
    s.original_mode = true;
    check(s.view_max_width() == 640, "Original-Modus bleibt 4:3");

    // Szene in Ausgabeauflösung (Settings::sharp, silver.ini scharf=): Vorgabe aus, 2 bis 4, Original-Modus immer 1.
    Settings sharp;
    check(sharp.sharp_factor() == 1 && parse_settings(format_settings(sharp)).sharp == 1, "scharf: Vorgabe aus");
    sharp.sharp = 4;
    check(sharp.sharp_factor() == 4 && parse_settings(format_settings(sharp)).sharp == 4, "scharf=4 gespeichert");
    std::vector<std::string> warnings;
    check(parse_settings("scharf=2\n", &warnings).sharp == 2 && warnings.empty(), "scharf=2 gelesen");
    check(parse_settings("scharf=7\n", &warnings).sharp == 1 && !warnings.empty(), "scharf=7: Warnung, Vorgabe bleibt");
    sharp.sharp = 0;
    check(parse_settings(format_settings(sharp)).sharp == 0 && parse_settings("scharf=auto\n").sharp == 0,
          "scharf=auto gespeichert und gelesen");
    check(sharp.sharp_factor(480) == 1 && sharp.sharp_factor(720) == 2 && sharp.sharp_factor(1080) == 2 &&
              sharp.sharp_factor(1440) == 3 && sharp.sharp_factor(2160) == 4 && sharp.sharp_factor(4320) == 4,
          "auto: Fensterhöhe geteilt durch 480, gerundet, 1 bis 4");
    sharp.original_mode = true;
    check(sharp.sharp_factor(2160) == 1, "Original-Modus: nie scharf, auch nicht automatisch");
}

SILVER_TEST(wide_camera) {
    const WideView small = wide_view(640, 480), big = wide_view(960, 1280), flat = wide_view(992, 480);
    check(small.width == 640 && small.height == 360 && big.width == 853 && big.height == 480 && flat.width == 853 &&
              flat.height == 480,
          "16:9 passt in den Raum: 640x360, 853x480, 853x480");
    check(wide_scroll_x(0, 640, 640) == 0 && wide_scroll_x(0, 992, 854) == 0 && wide_scroll_x(176, 992, 854) == 69 &&
              wide_scroll_x(352, 992, 854) == 138,
          "waagrecht: Mitte des Originalbilds, am Rand angehalten");
    check(wide_scroll_y(0, 480, 360, 300) == 77 && wide_scroll_y(0, 480, 360, 470) == 120 &&
              wide_scroll_y(0, 480, 360, 50) == 0 && wide_scroll_y(0, 480, 360, -1) == 60 &&
              wide_scroll_y(200, 960, 360, 300) == 200,
          "senkrecht: folgt dem Helden, bleibt im Originalbild, ohne Held die Mitte");
}

SILVER_TEST_DATA(scene_zoom) {
    const GameData data(game_dir);
    const std::vector<uint8_t> bytes = read_file(data.path("levels/verdante/davhouse/davhouse.pak"));
    const RoomPak pak = parse_room_pak({bytes.data(), bytes.size()});
    const RoomData rd = parse_room_data(pak);
    const RoomScene scene(pak, rd);
    Surface one(640, 360), three(1920, 1080);
    scene.draw(one, 0, 60, {});
    scene.draw(three, 0, 60, {}, SceneOptions(), 3.0f);
    // Bei Faktor 3 liegt die Mitte jedes 3x3-Felds genau auf einem Pixel der Vorlage.
    size_t same = 0;
    for (int y = 0; y < 360; ++y)
        for (int x = 0; x < 640; ++x)
            same += three.pixels()[size_t(y * 3 + 1) * 1920 + x * 3 + 1] == one.pixels()[size_t(y) * 640 + x];
    check(same == 640 * 360, "Hintergrund dreifach: Feldmitten gleich dem Original (" + std::to_string(same) + ")");
}
