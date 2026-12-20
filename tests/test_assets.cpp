// Alle Leser gegen alle Dateien der installierten Fassung. Jeder Fehler nennt die Datei.
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

#include "assets/dialog.h"
#include "assets/game_data.h"
#include "assets/image.h"
#include "assets/model.h"
#include "assets/room_pak.h"
#include "assets/sprite_sheet.h"
#include "check.h"
#include "core/file.h"
#include "core/rnc.h"

using namespace silver;
using silver::test::check;

namespace {

ByteView view(const std::vector<uint8_t>& v) {
    return {v.data(), v.size()};
}

// Läuft über alle Dateien einer Endung und zählt Fehler; die ersten Fehler werden mit Datei ausgegeben.
template <typename Fn>
void for_all(const GameData& data, const char* ext, size_t expected_min, Fn fn) {
    std::vector<std::string> files = data.find(ext);
    size_t bad = 0;
    for (const std::string& f : files) {
        try {
            fn(f);
        } catch (const std::exception& e) {
            if (++bad <= 12) std::printf("     %s: %s\n", f.c_str(), e.what());
        }
    }
    check(files.size() >= expected_min, std::string(ext) + ": " + std::to_string(files.size()) + " Dateien gefunden");
    check(bad == 0, std::string(ext) + ": alle lesbar (" + std::to_string(bad) + " Fehler)");
}

}  // namespace

SILVER_TEST(rnc_crc_known_value) {
    // CRC-16/ARC (Polynom 0xA001 gespiegelt, Start 0) von "123456789" ist 0xBB3D.
    const char* s = "123456789";
    check(rnc_crc(reinterpret_cast<const uint8_t*>(s), 9) == 0xBB3D, "RNC-CRC entspricht CRC-16/ARC");
}

SILVER_TEST_DATA(raw_images) {
    GameData data(game_dir);
    for_all(data, "raw", 2, [](const std::string& f) {
        RawImage img = parse_raw(view(read_file(f)));
        if (img.header.magic0 != 0 || img.header.magic1 != 1) throw std::runtime_error("Kopfkonstanten");
    });
    RawImage menu = parse_raw(view(read_file(data.path("levels/menu.raw"))));
    check(menu.image.width == 640 && menu.image.height == 480, "menu.raw ist 640x480");
}

SILVER_TEST_DATA(palettes) {
    GameData data(game_dir);
    std::vector<uint8_t> pal = read_file(data.fixed_palette());
    check(pal.size() == 768, "fixed.pal hat 768 Byte");
}

SILVER_TEST_DATA(room_paks) {
    GameData data(game_dir);
    std::map<std::string, int> sizes;  // Größen der unbekannten Abschnitte, gezählt
    std::map<std::string, int> dims;
    for_all(data, "pak", 300, [&](const std::string& f) {
        std::vector<uint8_t> file = read_file(f);
        if (read_rnc_header(view(file)).method != 1) throw std::runtime_error("nicht RNC-Methode 1");
        RoomPak pak = parse_room_pak(view(file));
        const RawImage& bg = pak.background;
        ++dims[std::to_string(bg.image.width) + "x" + std::to_string(bg.image.height)];
        char key[128];
        std::snprintf(key, sizeof(key), "3=%zu/px 4=%zu/px 5=%zu", pak.sections[3].size / bg.header.pixel_bytes,
                      pak.sections[4].size / bg.header.pixel_bytes, pak.sections[5].size);
        ++sizes[key];
    });
    for (const auto& d : dims) std::printf("     Hintergrund %s: %d\n", d.first.c_str(), d.second);
    for (const auto& s : sizes) std::printf("     Abschnitte %s: %d\n", s.first.c_str(), s.second);
    // Ein Eintrag je Raumordner (308 PAK in 280 Ordnern, GOG 1.23), Prüfung der Einzelheiten in test_navigation.
    check(list_rooms(data).size() >= 270, "Raumliste aus den PAK (" + std::to_string(list_rooms(data).size()) + ")");
}

// The Russian GOG font.spr: size field smaller than the file, leftover bytes behind the last frame (GitHub issue 2).
SILVER_TEST(sprite_sheet_stale_size_field) {
    // Header (size, id, format Plain, 1 frame, 0, 0 anims, 0), frame table (size 1, 1x1 at 0,0), frame, leftovers.
    const uint32_t words[] = {4, 7, 2, 1, 0, 0, 0, 1, 1, 1, 0, 0, 1};
    std::vector<uint8_t> file(sizeof(words));
    std::memcpy(file.data(), words, sizeof(words));
    file.insert(file.end(), {42, 0xaa, 0xbb});
    const SpriteSheet s = parse_sprite_sheet({file.data(), file.size()});
    check(s.frames.size() == 1 && decode_sprite(s, 0).image.pixels[0] == 42, "frame read despite stale size field");
    bool thrown = false;
    try {
        parse_sprite_sheet({file.data(), sizeof(words)});
    } catch (const std::exception&) {
        thrown = true;
    }
    check(thrown, "truncated file still rejected");
}

SILVER_TEST_DATA(sprite_sheets) {
    GameData data(game_dir);
    std::map<int, int> formats;
    std::set<std::string> out_of_range;
    for_all(data, "spr", 40, [&](const std::string& f) {
        std::vector<uint8_t> file = read_file(f);
        SpriteSheet s = parse_sprite_sheet(view(file));
        ++formats[int(s.format)];
        for (size_t i = 0; i < s.frames.size(); ++i) decode_sprite(s, i);
        for (const SpriteAnim& a : s.anims)
            for (int32_t idx : a.indices)
                if (idx >= 0 && size_t(idx) >= s.frames.size()) {
                    out_of_range.insert(f.substr(f.find_last_of("\\/") + 1));
                    break;
                }
    });
    // Fehler in den Originaldaten: bigguns.spr (2 Bilder, Animationen zeigen auf Bild 2 und 3) und spinall.spr
    // (Animation mit 74 Bildern bei 30 vorhandenen, silvie kürzt sie auf 30). Die Engine muss das abfangen.
    check(out_of_range == std::set<std::string>{"bigguns.spr", "spinall.spr"},
          "Animationen außerhalb der Bilder nur in bigguns.spr und spinall.spr (" +
              std::to_string(out_of_range.size()) + ")");
    for (const auto& f : formats) std::printf("     Art %d: %d Dateien\n", f.first, f.second);
}

SILVER_TEST_DATA(dialogs) {
    GameData data(game_dir);
    size_t replies = 0;
    for_all(data, "eng", 80, [&](const std::string& f) { replies += parse_dialog(view(read_file(f))).replies.size(); });
    check(replies > 0, "Dialoge enthalten Antworten (" + std::to_string(replies) + ")");
}

SILVER_TEST_DATA(models) {
    GameData data(game_dir);
    size_t meshes = 0, with_extra = 0, files_with_extra = 0;
    for_all(data, "chr", 300, [&](const std::string& f) {
        std::vector<uint8_t> file = read_file(f);
        Model m = parse_model(view(file));
        meshes += m.meshes.size();
        size_t before = with_extra;
        for (const ModelMesh& mesh : m.meshes) with_extra += mesh.extra.empty() ? 0 : 1;
        if (with_extra != before) ++files_with_extra;
    });
    check(meshes > 0, "Modelle enthalten Netze (" + std::to_string(meshes) + ")");
    // Stand der Doku (model.h, docs/formate.md): 93 Netze in 7 Dateien mit unbekanntem Zusatz.
    check(with_extra == 93 && files_with_extra == 7,
          "Netze mit Zusatz: " + std::to_string(with_extra) + " in " + std::to_string(files_with_extra) + " Dateien");
}

// Gibt Größe und Anfang der unbekannten Abschnitte eines Raums aus (Arbeitsgrundlage für docs/formate.md).
SILVER_TEST(room_pak_sections_dump) {
    GameData data(game_dir);
    for (const char* room : {"gno/boilarea", "palace/happy", "global/global"}) {
        std::string path = data.room_pak(room);
        if (!file_exists(path)) continue;
        std::vector<uint8_t> file = read_file(path);
        RoomPak pak = parse_room_pak(view(file));
        std::printf("     %s %dx%d\n", room, pak.background.image.width, pak.background.image.height);
        for (size_t i = 3; i < pak.sections.size(); ++i) {
            const ByteView& s = pak.sections[i];
            std::printf("       %zu: %zu Byte:", i, s.size);
            for (size_t k = 0; k < s.size && k < 48; ++k) std::printf(" %02x", s[k]);
            std::printf("\n");
        }
    }
    check(true, "Abschnitte ausgegeben");
}
