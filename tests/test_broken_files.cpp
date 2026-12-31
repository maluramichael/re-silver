// Broken game files must end in an exception with a message, never in a crash, a read out of bounds or a giant
// allocation. The cases change bytes of files at random places, always the same ones (fixed seed), and repair the
// checksums, so that the damage reaches the readers behind them. They find most with the sanitizers (job "sanitizers"
// in .github/workflows/platforms.yml). SILVER_TEST_BROKEN_ROUNDS sets how often each file is changed.
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iterator>
#include <new>
#include <stdexcept>
#include <string>
#include <vector>

#include <ogg/ogg.h>

#include "assets/animation.h"
#include "assets/credits_script.h"
#include "assets/dialog.h"
#include "assets/game_data.h"
#include "assets/image.h"
#include "assets/model.h"
#include "assets/room_data.h"
#include "assets/room_pak.h"
#include "assets/script.h"
#include "assets/sprite_sheet.h"
#include "audio/sound_table.h"
#include "check.h"
#include "core/file.h"
#include "core/rnc.h"
#include "game/game_session.h"
#include "game/savegame.h"
#include "re/inflate.h"
#include "re/wave.h"
#include "script/game_vars.h"
#include "script/null_api.h"
#include "script/vm.h"
#include "ui/world_map.h"
#include "video/avi.h"
#include "video/converted_video.h"
#include "video/jpeg.h"
#include "video/room_anim.h"
#include "video/smacker_frame.h"
#include "video/theora_film.h"
#include "world/exits.h"
#include "world/navigation.h"
#include "world/room_walk.h"

using namespace silver;
using silver::test::check;

namespace {

using Bytes = std::vector<uint8_t>;
using Reader = std::function<void(ByteView)>;
using Repair = std::function<void(Bytes&)>;

constexpr size_t kWholeFile = size_t(-1);

ByteView view(const Bytes& b) {
    return {b.data(), b.size()};
}

uint32_t next_random(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

uint32_t below(uint32_t& state, size_t limit) {
    next_random(state);
    return limit == 0 ? 0 : uint32_t((state >> 8) % limit);
}

// An exception with a message is the right answer to a broken file. Running out of memory is not: then a size from
// the file was believed.
void expect_success_or_message(const std::string& what, const std::function<void()>& read) {
    try {
        read();
    } catch (const std::bad_alloc&) {
        check(false, what + ": a size from the file was allocated unchecked");
    } catch (const std::length_error&) {
        check(false, what + ": a size from the file was allocated unchecked");
    } catch (const std::exception& e) {
        if (!*e.what()) check(false, what + ": exception without a message");
    }
}

// Overwrites a value of 1, 2 or 4 bytes with one that is likely to hurt: limits, small numbers, neighbours of the old.
void change_value(Bytes& bytes, size_t at, uint32_t& state) {
    static constexpr uint32_t kNasty[] = {0,      1,       2,          0x7f,       0xff,      0x7fff,
                                          0xffff, 0x10000, 0x7fffffff, 0x80000000, 0xffffffff};
    static constexpr size_t kWidths[] = {1, 2, 4};
    const size_t width = (std::min)(kWidths[below(state, std::size(kWidths))], bytes.size() - at);
    uint32_t value = 0;
    std::memcpy(&value, bytes.data() + at, width);
    switch (below(state, 3)) {
        case 0:
            value = kNasty[below(state, std::size(kNasty))];
            break;
        case 1:
            value = next_random(state);
            break;
        default:
            value += below(state, 9) - 4u;
            break;
    }
    std::memcpy(bytes.data() + at, &value, width);
}

int rounds(int normal) {
    const char* text = std::getenv("SILVER_TEST_BROKEN_ROUNDS");
    return text && *text ? std::atoi(text) : normal;
}

struct Damage {
    int count = 0;              // how often the file is changed
    size_t reach = kWholeFile;  // changes stay in the first bytes, where the counts and offsets are
    Repair repair;              // puts checksums right again
};

// Changes one to four values, in every eighth round the file is cut off as well.
void read_changed(const std::string& what, const Bytes& original, const Damage& damage, const Reader& read) {
    uint32_t state = 0x7654321u;
    for (int round = 0; round < rounds(damage.count); ++round) {
        Bytes bytes = original;
        for (uint32_t n = below(state, 4) + 1; n > 0; --n) {
            const size_t reach = (std::min)(damage.reach, bytes.size());
            const size_t near_start = below(state, 2) == 0 ? (std::min)(reach, size_t(0x80)) : reach;
            change_value(bytes, below(state, near_start), state);
        }
        if (below(state, 8) == 0) bytes.resize(below(state, bytes.size()) + 1);
        if (damage.repair) damage.repair(bytes);
        expect_success_or_message(what + " round " + std::to_string(round), [&] { read(view(bytes)); });
    }
}

void append32(Bytes& bytes, uint32_t value) {
    for (int shift = 0; shift < 32; shift += 8) bytes.push_back(uint8_t(value >> shift));
}

void append32_big_endian(Bytes& bytes, uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8) bytes.push_back(uint8_t(value >> shift));
}

void append16_big_endian(Bytes& bytes, uint32_t value) {
    bytes.push_back(uint8_t(value >> 8));
    bytes.push_back(uint8_t(value));
}

void append_text(Bytes& bytes, const char* text) {
    bytes.insert(bytes.end(), text, text + std::strlen(text));
}

Bytes noise(size_t size, uint32_t& state) {
    Bytes out(size);
    std::generate(out.begin(), out.end(), [&] { return uint8_t(below(state, 256)); });
    return out;
}

bool throws(const std::function<void()>& run) {
    try {
        run();
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}

// Readers, each with what the game does with the result.

void read_sprites(ByteView b) {
    const SpriteSheet sheet = parse_sprite_sheet(b);
    for (size_t i = 0; i < sheet.frames.size(); ++i)
        expect_success_or_message("sprite " + std::to_string(i), [&] { decode_sprite(sheet, i); });
}

void read_animation(ByteView b) {
    const Animation a = parse_animation(b);
    for (const float frame : {0.0f, 1.5f, float(a.last_frame)}) sample_animation(a, a.node_count % 256, frame);
}

void read_script(ByteView b) {
    const ScriptFile file = parse_script(b);
    NullApi api;
    GameVars vars;
    ScriptVm vm(api, vars);
    vm.load(file, "gno/boilarea", "gno");
    vm.enter();
    vm.tick();
    find_room_anims(file);
}

void read_unpacked_room(ByteView b) {
    RoomPak pak;
    pak.unpacked.assign(b.begin(), b.end());
    pak.sections = split_sections(view(pak.unpacked));
    if (pak.sections.size() < kRoomPakSections) return;
    expect_success_or_message("background",
                              [&] { make_raw(parse_raw_header(pak.sections[0]), pak.sections[1], pak.sections[2]); });
    expect_success_or_message("occlusion", [&] {
        const RoomOcclusion occlusion = parse_room_occlusion(pak.sections[3]);
        for (int y = 0; y < 480; y += 16)
            for (int x = 0; x < 640; x += 16) occlusion.hides(x, y, 1000.0f);
    });
    const RoomGeometry geometry = parse_room_geometry(pak.sections[4]);
    const RoomWalkData walk = parse_room_walk(geometry);
    room_exits(geometry, walk, LevelTable());
    const NavMesh mesh(geometry, walk);
    if (geometry.vertices.size() > 1) mesh.find_path(geometry.vertices.front(), geometry.vertices.back());
    make_projection(parse_room_camera(pak.sections[5]), 640, 480);
}

void read_wave(ByteView b) {
    re::decode_wave(b);
}

void read_smacker(ByteView b) {
    SmackerDecoder decoder(b);
    decoder.set_audio_callback([](const re::PcmBlock&) {});
    for (int i = 0; i < 6 && decoder.next_frame(true); ++i) {
    }
}

void read_avi(ByteView b) {
    const AviFile avi = parse_avi(b);
    for (size_t i = 0; i < avi.streams.size(); ++i) {
        if (avi.streams[i].type != "auds") continue;
        AviAudioDecoder sound(b, avi.streams[i], int(i));
        for (int k = 0; k < 20 && sound.next([](const PcmBlock&) {}); ++k) {
        }
    }
}

void read_theora(ByteView b) {
    TheoraFilm film(b);
    for (size_t i = 0; i < (std::min)(film.frame_count(), size_t(6)); ++i) film.frame(i);
    film.frame(0);
}

void read_jpeg(ByteView b) {
    JpegDecoder decoder;
    std::vector<uint32_t> pixels;
    decoder.decode(b, pixels);
}

struct NamedReader {
    const char* name;
    Reader read;
};

const std::vector<NamedReader>& readers() {
    static const std::vector<NamedReader> all = {
        {"rnc", [](ByteView b) { rnc_unpack(b); }},
        {"palette", [](ByteView b) { parse_palette(b); }},
        {"raw picture", [](ByteView b) { parse_raw(b); }},
        {"sprites", read_sprites},
        {"model", [](ByteView b) { parse_model(b); }},
        {"animation", read_animation},
        {"dialog", [](ByteView b) { parse_dialog(b); }},
        {"script", read_script},
        {"room sections", read_unpacked_room},
        {"occlusion", [](ByteView b) { parse_room_occlusion(b); }},
        {"geometry", [](ByteView b) { parse_room_geometry(b); }},
        {"camera", [](ByteView b) { parse_room_camera(b); }},
        {"credits", [](ByteView b) { parse_exe_credits(b); }},
        {"wave", read_wave},
        {"smacker", read_smacker},
        {"avi", read_avi},
        {"theora", read_theora},
        {"jpeg", read_jpeg},
        {"save", [](ByteView b) { game::decode_save(b); }},
    };
    return all;
}

// Checksums

void repair_rnc(Bytes& b) {
    if (b.size() <= kRncHeaderSize) return;
    const size_t packed = b.size() - kRncHeaderSize;
    Bytes size;
    append32_big_endian(size, uint32_t(packed));
    std::copy(size.begin(), size.end(), b.begin() + 8);
    const uint16_t crc = rnc_crc(b.data() + kRncHeaderSize, packed);
    b[14] = uint8_t(crc >> 8);
    b[15] = uint8_t(crc);
}

void repair_script(Bytes& b) {
    b.resize(b.size() / 4 * 4);
    if (b.size() < 4) return;
    const uint32_t sum = script_checksum(view(b));
    std::memcpy(b.data(), &sum, sizeof(sum));
}

void repair_save(Bytes& b) {
    if (b.size() < 4) return;
    const uint32_t crc = re::crc32(b.data(), b.size() - 4);
    std::memcpy(b.data() + b.size() - 4, &crc, sizeof(crc));
}

void repair_ogg(Bytes& b) {
    constexpr size_t kPageHeader = 27;
    size_t at = 0;
    while (at + kPageHeader <= b.size() && std::memcmp(b.data() + at, "OggS", 4) == 0) {
        const size_t header = kPageHeader + b[at + 26];
        if (at + header > b.size()) return;
        size_t body = 0;
        for (size_t i = kPageHeader; i < header; ++i) body += b[at + i];
        if (at + header + body > b.size()) return;
        ogg_page page{b.data() + at, long(header), b.data() + at + header, long(body)};
        ogg_page_checksum_set(&page);
        at += header + body;
    }
}

// Made-up files

// Picture of 32 x 32 with three components. The scan is noise under flat Huffman tables, so the coefficients reach
// every value the format allows.
Bytes made_up_jpeg(uint32_t& state) {
    Bytes b = {0xff, 0xd8};
    const auto segment = [&b](uint8_t marker, const Bytes& body) {
        b.push_back(0xff);
        b.push_back(marker);
        append16_big_endian(b, uint32_t(body.size() + 2));
        b.insert(b.end(), body.begin(), body.end());
    };
    Bytes quant(65, 0xff);
    quant[0] = 0;
    segment(0xdb, quant);
    segment(0xc0, {8, 0, 32, 0, 32, 3, 1, 0x22, 0, 2, 0x11, 0, 3, 0x11, 0});
    Bytes dc(17, 0);
    dc[4] = 12;
    for (uint8_t i = 0; i < 12; ++i) dc.push_back(i);
    segment(0xc4, dc);
    Bytes ac(17, 0);
    ac[0] = 0x10;
    ac[8] = 0xff;
    for (int i = 0; i < 0xff; ++i) ac.push_back(uint8_t(i));
    segment(0xc4, ac);
    segment(0xda, {3, 1, 0, 2, 0, 3, 0, 0, 63, 0});
    for (const uint8_t byte : noise(0x1000, state))
        if (byte != 0xff) b.push_back(byte);
    b.push_back(0xff);
    b.push_back(0xd9);
    return b;
}

void append_riff_chunk(Bytes& out, const char* id, const Bytes& body) {
    append_text(out, id);
    append32(out, uint32_t(body.size()));
    out.insert(out.end(), body.begin(), body.end());
    if (body.size() % 2) out.push_back(0);
}

Bytes riff_list(const char* kind) {
    Bytes b;
    append_text(b, kind);
    return b;
}

struct SoundFormat {
    uint32_t tag, channels, rate, block_align, bits;
};

Bytes made_up_avi(const SoundFormat& f, const Bytes& sound) {
    Bytes strh;
    append_text(strh, "auds");
    strh.resize(48);
    Bytes strf;
    append32(strf, f.tag | f.channels << 16);
    append32(strf, f.rate);
    append32(strf, 0);
    append32(strf, f.block_align | f.bits << 16);
    Bytes strl = riff_list("strl");
    append_riff_chunk(strl, "strh", strh);
    append_riff_chunk(strl, "strf", strf);
    Bytes avih(40);
    avih[24] = 1;  // number of streams
    Bytes hdrl = riff_list("hdrl");
    append_riff_chunk(hdrl, "avih", avih);
    append_riff_chunk(hdrl, "LIST", strl);
    Bytes movi = riff_list("movi");
    append_riff_chunk(movi, "00wb", sound);
    Bytes body = riff_list("AVI ");
    append_riff_chunk(body, "LIST", hdrl);
    append_riff_chunk(body, "LIST", movi);
    Bytes file;
    append_riff_chunk(file, "RIFF", body);
    return file;
}

// Film of 4 x 4 with one frame and one sound track; the trees of the picture are empty.
Bytes made_up_smacker(uint32_t sound_format, const Bytes& sound) {
    Bytes frame;
    append32(frame, uint32_t(sound.size() + 4));
    frame.insert(frame.end(), sound.begin(), sound.end());
    frame.resize((frame.size() + 3) / 4 * 4 + 4);

    Bytes b;
    append_text(b, "SMK2");
    for (const uint32_t v : {4u, 4u, 1u, 100u, 0u}) append32(b, v);  // size, frames, time of a frame, flags
    b.resize(b.size() + 7 * 4);
    append32(b, 4);  // size of the trees
    b.resize(b.size() + 4 * 4);
    append32(b, sound_format);
    b.resize(b.size() + 6 * 4 + 4);
    append32(b, uint32_t(frame.size()));
    b.push_back(2);  // the frame has a block of the first sound track
    append32(b, 0);  // four trees that are not there
    b.insert(b.end(), frame.begin(), frame.end());
    return b;
}

// Script whose expressions lie in each other, each one claims as many items as there are words left.
Bytes made_up_nested_script(uint32_t words) {
    constexpr uint32_t kHeader = 0x20, kBlock = 0xfffffffc, kExpression = 0xfffffffd;
    std::vector<uint32_t> code = {kBlock, words, 1, 0};  // if
    while (code.size() < 200 * 4) code.insert(code.end(), {kExpression, words - uint32_t(code.size()), 6, 0});
    code.resize(words);
    Bytes b;
    const uint32_t table = kHeader + 4 * words, end = table + 4;
    for (const uint32_t v : {1u, kHeader, table, 0u, end, 0u, end, end}) append32(b, v);
    for (const uint32_t v : code) append32(b, v);
    append32(b, 0);  // the script starts at word 0
    return b;
}

Bytes game_file(const GameData& data, const std::string& rel) {
    return read_file(data.path(rel));
}

}  // namespace

// A damaged save can name a folder as its room. Linux opens folders like files, with a size of LONG_MAX.
SILVER_TEST(broken_file_is_folder) {
    check(throws([] { read_file(SILVER_SOURCE_DIR); }), "a folder is refused");
}

SILVER_TEST(broken_rnc_size) {
    Bytes packed = {'R', 'N', 'C', 1};
    append32_big_endian(packed, 0xfffffff0u);  // unpacked size
    append32_big_endian(packed, 32);
    packed.resize(kRncHeaderSize + 32);
    repair_rnc(packed);
    check(throws([&] { rnc_unpack(view(packed)); }), "a size the stream cannot reach is refused");
}

SILVER_TEST(broken_sprite_size) {
    for (const uint32_t side : {0x7fffffffu, 0xffffffffu, 100000u}) {
        Bytes b;
        for (const uint32_t v : {0u, 0u, 2u, 1u, 0u, 0u, 0u}) append32(b, v);  // header: one plain picture
        for (const uint32_t v : {4u, side, side, 0u, 0u, 4u, 0u}) append32(b, v);
        check(throws([&] { decode_sprite(parse_sprite_sheet(view(b)), 0); }),
              "a picture of " + std::to_string(side) + " pixels a side is refused");
    }
}

SILVER_TEST(broken_script_item_counts) {
    std::string message;
    try {
        parse_script(view(made_up_nested_script(200000)));
    } catch (const std::runtime_error& e) {
        message = e.what();
    }
    check(message.find("Ausdruck erwartet") != std::string::npos, "the code ends inside the expressions: " + message);
}

SILVER_TEST(broken_occlusion_set) {
    Bytes b;
    for (const uint32_t v : {1u, 1u, 32u, 0u, 0u, 0u, 0u, 1u}) append32(b, v);       // one tile, one more set
    for (const uint32_t v : {0u, 0x7ffffff0u, 0x7ffffff0u, 1u, 1u}) append32(b, v);  // far outside of the room
    append32(b, 8);
    b.resize(b.size() + 64);
    check(throws([&] { parse_room_occlusion(view(b)); }), "a set outside of the room is refused");
}

SILVER_TEST(broken_walk_plane_count) {
    const Bytes head(0x404, 0), tail(64, 0);
    RoomGeometry geometry;
    geometry.header_rest = view(head);
    geometry.tail = view(tail);
    geometry.count_d = 0x7fffffff;
    check(throws([&] { parse_room_walk(geometry); }), "more planes than the section holds are refused");
}

// None of the films of the game has sound, so the damaged real ones never get there.
SILVER_TEST(broken_smacker_sound) {
    constexpr uint32_t kPresent = 0x40000000, kPacked = 0x80000000, kRate = 22050;
    uint32_t state = 0x31415926u;
    const Bytes raw = made_up_smacker(kPresent | kRate, noise(256, state));
    check(!throws([&] { read_smacker(view(raw)); }), "a film with 8 bit sound is readable");
    read_changed("Smacker with raw sound", raw, {200, kWholeFile, {}}, read_smacker);
    Bytes sound;
    append32(sound, 0xfffffff0u);  // unpacked size
    append32(sound, 1);            // there is data: mono, 8 bit, without a tree
    append32(sound, 0);
    const Bytes packed = made_up_smacker(kPresent | kPacked | kRate, sound);
    check(throws([&] { read_smacker(view(packed)); }), "4 GB of sound in one frame are refused");
}

// The game plays the sound of a film block by block; a block size of 0 must not go round for ever.
SILVER_TEST(broken_avi_sound_format) {
    const Bytes sound(64, 0);
    const SoundFormat good{0x11, 2, 22050, 32, 4};
    expect_success_or_message("made-up AVI", [&] { read_avi(view(made_up_avi(good, sound))); });
    check(!throws([&] { read_avi(view(made_up_avi(good, sound))); }), "the made-up AVI itself is readable");
    SoundFormat no_block = good, no_rate = good, no_channels{1, 0, 22050, 4, 16};
    no_block.block_align = 0;
    no_rate.rate = 0;
    check(throws([&] { read_avi(view(made_up_avi(no_block, sound))); }), "block size 0 is refused");
    check(throws([&] { read_avi(view(made_up_avi(no_rate, sound))); }), "sample rate 0 is refused");
    check(throws([&] { read_avi(view(made_up_avi(no_channels, sound))); }), "sound without channels is refused");
}

SILVER_TEST(broken_avi_sound_noise) {
    uint32_t state = 0x13579bdfu;
    for (const uint32_t tag : {1u, 2u, 0x11u})
        for (const uint32_t channels : {1u, 2u}) {
            constexpr size_t kBlock = 512;
            Bytes sound = noise(0x4000, state);
            // Block heads the decoders accept: number of the predictor (MS), index of the step (IMA).
            for (size_t block = 0; block < sound.size(); block += kBlock)
                for (const size_t at : {0, 1, 2, 6}) sound[block + at] %= 7;
            const Bytes file = made_up_avi({tag, channels, 22050, uint32_t(kBlock), tag == 1 ? 16u : 4u}, sound);
            const std::string what = "AVI sound " + std::to_string(tag);
            check(!throws([&] { read_avi(view(file)); }), what + " as noise is readable");
            read_changed(what, file, {100, 0x100, {}}, read_avi);
        }
}

SILVER_TEST(broken_jpeg) {
    uint32_t state = 0x2468ace1u;
    for (int i = 0; i < 20; ++i) {
        const Bytes picture = made_up_jpeg(state);
        expect_success_or_message("made-up JPEG", [&] { read_jpeg(view(picture)); });
        read_changed("JPEG", picture, {10, kWholeFile, {}}, read_jpeg);
    }
}

// Two codes of one bit fill the table completely, a third one does not fit any more.
SILVER_TEST(broken_jpeg_code_table) {
    Bytes picture = {0xff, 0xd8, 0xff, 0xc4, 0, 2 + 17 + 3, 0, 3};
    picture.resize(picture.size() + 15 + 3);
    check(throws([&] { read_jpeg(view(picture)); }), "more codes than fit into their length are refused");
}

SILVER_TEST(broken_jpeg_size) {
    const Bytes picture = {0xff, 0xd8, 0xff, 0xc0, 0, 17,   8, 0xff, 0xff, 0xff, 0xff,
                           3,    1,    0x22, 0,    2, 0x11, 0, 3,    0x11, 0};
    check(throws([&] { read_jpeg(view(picture)); }), "a picture of 65535 x 65535 is refused");
}

SILVER_TEST(broken_theora_film) {
    const Bytes film = read_file(join_path(SILVER_SOURCE_DIR, "tests/data/three_colors.ogv"));
    read_changed("three_colors.ogv", film, {200, kWholeFile, repair_ogg}, read_theora);
}

// Three pictures of this size are allocated before the first one is read.
SILVER_TEST(broken_theora_size) {
    Bytes film = read_file(join_path(SILVER_SOURCE_DIR, "tests/data/three_colors.ogv"));
    constexpr size_t kPacket = 28, kMacroblocks = kPacket + 10;  // first page, width and height in blocks of 16
    check(std::memcmp(film.data() + kPacket + 1, "theora", 6) == 0, "the film starts with the Theora header");
    film[kMacroblocks] = film[kMacroblocks + 2] = 4;
    repair_ogg(film);
    check(throws([&] { read_theora(view(film)); }), "a picture of more than 16384 x 16384 is refused");
}

SILVER_TEST(broken_blocks_for_every_reader) {
    uint32_t state = 0x1234567u;
    for (const NamedReader& r : readers()) {
        for (const size_t size : {0u, 1u, 4u, 16u, 0x7cu, 0x100u, 0x1000u}) {
            const std::string what = std::string(r.name) + ", " + std::to_string(size) + " bytes of ";
            expect_success_or_message(what + "zeros", [&] { r.read(view(Bytes(size, 0))); });
            expect_success_or_message(what + "ones", [&] { r.read(view(Bytes(size, 0xff))); });
            const Bytes random = noise(size, state);
            expect_success_or_message(what + "noise", [&] { r.read(view(random)); });
        }
    }
}

SILVER_TEST_DATA(broken_room_files) {
    const GameData data(game_dir);
    for (const char* room : {"gno/boilarea", "verdante/davhouse"}) {
        const Bytes packed = read_file(data.room_pak(room));
        read_changed(std::string(room) + " packed", packed, {40, kWholeFile, repair_rnc},
                     [](ByteView b) { parse_room_data(parse_room_pak(b)); });
        const Bytes unpacked = rnc_unpack(view(packed));
        read_changed(room, unpacked, {40, kWholeFile, {}}, read_unpacked_room);
        const std::vector<ByteView> sections = split_sections(view(unpacked));
        const auto section = [&](size_t i, const Reader& read) {
            read_changed(std::string(room) + " section " + std::to_string(i),
                         Bytes(sections[i].begin(), sections[i].end()), {200, kWholeFile, {}}, read);
        };
        section(3, [](ByteView b) { parse_room_occlusion(b); });
        section(4, [](ByteView b) {
            const RoomGeometry geometry = parse_room_geometry(b);
            const NavMesh mesh(geometry, parse_room_walk(geometry));
        });
        section(5, [](ByteView b) { make_projection(parse_room_camera(b), 640, 480); });
    }
}

SILVER_TEST_DATA(broken_pictures_and_models) {
    const GameData data(game_dir);
    read_changed("menu.raw", game_file(data, "levels/menu.raw"), {40, 0x100, {}}, [](ByteView b) { parse_raw(b); });
    for (const char* file : {"sprites/font.spr", "sprites/mouse.spr", "sprites/fireorb.spr", "sprites/alphaspr.spr"})
        read_changed(file, game_file(data, file), {100, kWholeFile, {}}, read_sprites);
    read_changed("david.chr", game_file(data, "chars/david/david.chr"), {200, kWholeFile, {}},
                 [](ByteView b) { parse_model(b); });
    for (const char* file : {"chars/david/stdstill.anm", "chars/david/flip.an2"})
        read_changed(file, game_file(data, file), {200, kWholeFile, {}}, read_animation);
}

SILVER_TEST_DATA(broken_scripts) {
    const GameData data(game_dir);
    for (const char* file : {"levels/gno/boilarea/boilarea.sct", "chars/david/david.sct"})
        read_changed(file, game_file(data, file), {300, kWholeFile, repair_script}, read_script);
    read_changed("levels.sct", game_file(data, "levels/levels.sct"), {100, kWholeFile, repair_script},
                 [](ByteView b) { parse_level_table(parse_script(b)); });
    read_changed("map.sct", game_file(data, "levels/map.sct"), {200, kWholeFile, repair_script},
                 [](ByteView b) { ui::parse_map_locations(parse_script(b)); });
    read_changed("sfxdefs.sct", game_file(data, "sound/sfxdefs.sct"), {100, kWholeFile, repair_script},
                 [](ByteView b) { parse_sound_table(parse_script(b)); });
}

SILVER_TEST_DATA(broken_dialogs_sounds_and_credits) {
    const GameData data(game_dir);
    const auto first = [&](const char* extension) {
        const std::vector<std::string> files = data.find(extension);
        if (files.empty()) throw std::runtime_error(std::string("no file with the extension ") + extension);
        return read_file(files.front());
    };
    // The text is stored scrambled by position, so the damage goes to the plain text.
    Bytes dialog = first("eng");
    unxor_dialog(dialog);
    read_changed("dialog", dialog, {200, kWholeFile, unxor_dialog}, [](ByteView b) { parse_dialog(b); });
    read_changed("sound", first("wav"), {200, 0x100, {}}, read_wave);
    const std::string exe = data.root_path("silver.exe");
    if (file_exists(exe))
        read_changed("silver.exe", read_file(exe), {20, 0x400, {}}, [](ByteView b) { parse_exe_credits(b); });
}

SILVER_TEST_DATA(broken_films) {
    const GameData data(game_dir);
    for (const char* file : {"levels/gno/boilarea/doordump.smk", "levels/gno/boilarea/oneframe.smk"})
        read_changed(file, game_file(data, file), {200, kWholeFile, {}}, read_smacker);
    read_changed("info.avi", game_file(data, "intro/info.avi"), {20, 0x1000, {}}, read_avi);
    const std::string converted = converted_video_path(data, "intro/info.avi", "");
    if (file_exists(converted))
        read_changed("converted info.avi", read_file(converted), {20, 0x4000, {}}, [](ByteView b) {
            MjpegAvi film(b);
            for (size_t i = 0; i < 3; ++i) film.frame(i);
        });
}

SILVER_TEST_DATA(broken_saves) {
    const GameData data(game_dir);
    game::GameSession session(data);
    session.start_in("gno/boilarea");
    for (int i = 0; i < 30; ++i) session.tick();
    const game::SaveGame save = game::capture_save(session, "broken");
    read_changed("save file", game::encode_save(save), {200, 0x200, repair_save},
                 [](ByteView b) { game::decode_save(b); });
    game::GameSession loaded(data);
    read_changed("session", save.session, {200, kWholeFile, {}}, [&](ByteView b) {
        game::load_session(loaded, b);
        for (int i = 0; i < 3; ++i) loaded.tick();
    });
}
