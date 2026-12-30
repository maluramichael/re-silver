// Filme: alle Smacker-Dateien vollständig dekodieren, AVI-Köpfe und -Ton lesen, Lage der Raumanimationen prüfen.
// Belege und Deutung: docs/module-video.md.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>

#include "assets/game_data.h"
#include "assets/room_data.h"
#include "assets/room_pak.h"
#include "assets/script.h"
#include "check.h"
#include "core/file.h"
#include "core/fnv.h"
#include "game/shell_flow.h"
#include "game_check.h"
#include "video/avi.h"
#include "video/room_anim.h"
#include "video/smacker.h"
#include "video/theora_film.h"
#include "widen.h"

using namespace silver;
using silver::test::check;

namespace {

ByteView view(const std::vector<uint8_t>& v) {
    return {v.data(), v.size()};
}

std::string lower(std::string s) {
    for (char& c : s) c = c == '\\' ? '/' : char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Frame count and FNV-1a 64 over palette and pixels of every frame, the ring frame left out.
std::string frame_hash(const std::string& file) {
    const MappedFile mf(file);
    SmackerDecoder dec(mf.view());
    uint64_t h = 14695981039346656037ull;
    int frames = 0;
    while (dec.next_frame(false)) {
        fnv(h, dec.palette().rgb, sizeof dec.palette().rgb);
        fnv(h, dec.image().pixels.data(), dec.image().pixels.size());
        ++frames;
    }
    char text[40];
    std::snprintf(text, sizeof text, "%d\t%016llx", frames, static_cast<unsigned long long>(h));
    return text;
}

}  // namespace

// The game flow lives in silver.exe and is not linked here, so this reads its source: films started by the flow were
// silent (card 5575), because only the viewer (-video) ever called start_audio.
SILVER_TEST(video_game_flow_sound) {
    const std::vector<uint8_t> bytes = read_file(std::string(SILVER_SOURCE_DIR) + "/app/game_shell.cpp");
    const std::string shell(bytes.begin(), bytes.end());
    check(shell.find("video->start_audio(*device") != std::string::npos, "game flow gives its films the audio device");
}

namespace {

// Opens a Smacker film and decodes its first frame, with the samples of that frame if it has a sound track.
void open_smacker_film(const std::string& path, size_t& sounding) {
    const MappedFile file(path);
    SmackerDecoder dec(file.view());
    size_t heard = 0;
    dec.set_audio_callback([&](const PcmBlock& b) { heard += b.frames; });
    check(dec.next_frame(false) && !dec.image().pixels.empty(), path + ": first frame");
    bool audio = false;
    for (const uint32_t rate : dec.header().audio_rate) audio = audio || rate != 0;
    if (!audio) return;
    ++sounding;
    check(heard > 0, path + ": samples");
}

// The sound of an AVI film comes from the AVI, its picture from the .ogv beside it (GOG releases).
void open_avi_film(const GameData& data, const std::string& name, bool gog, size_t& sounding) {
    const std::string avi_name = "intro/" + name + ".avi";
    const MappedFile file(data.path(avi_name));
    const AviFile avi = parse_avi(file.view());
    for (size_t i = 0; i < avi.streams.size(); ++i) {
        if (avi.streams[i].type != "auds") continue;
        AviAudioDecoder dec(file.view(), avi.streams[i], int(i));
        size_t heard = 0;
        check(dec.next([&](const PcmBlock& b) { heard += b.frames; }) && heard > 0, avi_name + ": samples");
        ++sounding;
    }
    const std::string ogv = data.path("intro/" + name + ".ogv");
    if (!file_exists(ogv)) {
        check(!gog, avi_name + ": a GOG release ships its .ogv");
        std::printf("     note: %s without .ogv, needs tools/convert_videos.py\n", avi_name.c_str());
        return;
    }
    const MappedFile picture(ogv);
    TheoraFilm film(picture.view());
    check(!film.frame(0).empty(), ogv + ": first frame");
}

// Frames a film with a broken 31st frame shows before it throws; -1 if it does not throw. The frame gets a palette
// block of length 0.
int frames_before_broken(std::vector<uint8_t> film) {
    const SmackerHeader h = parse_smacker_header(view(film));
    const size_t n = h.frames + (h.has_ring_frame() ? 1 : 0);
    size_t at = kSmackerHeaderSize + 5 * n + h.trees_size;
    for (size_t i = 0; i < 30; ++i) at += view(film).read<uint32_t>(kSmackerHeaderSize + 4 * i) & ~3u;
    film[kSmackerHeaderSize + 4 * n + 30] |= 1;
    film[at] = 0;
    int shown = 0;
    try {
        SmackerDecoder dec(view(film));
        while (dec.next_frame(false)) ++shown;
    } catch (const std::exception&) {
        return shown;
    }
    return -1;
}

}  // namespace

// Player report: films do not play. Every film of the installed edition opens, gives a first frame and, where it has
// sound, samples.
SILVER_TEST_DATA(report_movies) {
    const GameData data(game_dir);
    size_t opened = 0, sounding = 0;
    const auto open = [&](const std::string& name, const auto& film) {
        try {
            film();
            ++opened;
        } catch (const std::exception& e) {
            check(false, name + ": " + e.what());
        }
    };
    for (const std::string& f : data.find("smk")) open(f, [&] { open_smacker_film(f, sounding); });
    const bool gog = setup::check_game_dir(silver::test::widen(game_dir)).version.rfind(L"GOG", 0) == 0;
    for (const char* name : {"info", "intro", "out2", "outcomp"})
        open(name, [&] { open_avi_film(data, name, gog, sounding); });
    check(opened > 4 && sounding > 0,
          std::to_string(opened) + " films opened, " + std::to_string(sounding) + " sound tracks");

    // Broken data further in: the film opens and throws while it plays, see the next case.
    const int shown = frames_before_broken(read_file(data.path("intro/silver2.smk")));
    check(shown == 30, "a film with a broken frame: " + std::to_string(shown) + " frames, then an exception");
}

// A film that cannot be read is skipped and the game goes on.
SILVER_TEST(report_movies_broken_film_skipped) {
    const std::vector<uint8_t> junk(4096, 0x5A);
    for (const bool smacker : {true, false}) {
        bool thrown = false;
        try {
            if (smacker)
                const SmackerDecoder dec(view(junk));
            else
                parse_avi(view(junk));
        } catch (const std::exception&) {
            thrown = true;
        }
        check(thrown, std::string(smacker ? "Smacker" : "AVI") + ": an exception, no crash");
    }

    game::ShellFlow flow;
    flow.start(true);
    int films = 0;
    for (; films < 10 && flow.state() == game::ShellFlow::State::Movie; ++films) flow.movie_finished();
    check(films == 3 && flow.state() == game::ShellFlow::State::MainMenu, "start films skipped: the main menu");

    // app/ is not linked here: a frame that breaks while the film runs has to be caught there too.
    const auto source = [](const char* file) {
        const std::vector<uint8_t> bytes = read_file(std::string(SILVER_SOURCE_DIR) + "/app/" + file);
        return std::string(bytes.begin(), bytes.end());
    };
    const std::string view_code = source("video_view.cpp");
    const size_t show = view_code.find("bool VideoView::show(");
    check(source("game_shell.cpp").find("video->show(") != std::string::npos && show != std::string::npos &&
              view_code.find("catch (const std::exception", show) < view_code.find("VideoView::draw(Surface", show),
          "game flow catches a film that breaks while it plays");
}

SILVER_TEST_DATA(smacker_all) {
    GameData data(game_dir);
    std::vector<std::string> files = data.find("smk");
    size_t bad = 0, frames = 0, ring = 0, palettes = 0, size_ok = 0;
    size_t max_unused = 0, ring_equal = 0, ring_diff_shown = 0;
    double ring_min = 1.0;
    size_t ring_closer = 0;
    uint64_t blocks[4] = {};
    std::map<int, int> versions;
    for (const std::string& f : files) {
        try {
            MappedFile mf(f);
            SmackerDecoder dec(mf.view());
            const SmackerHeader& h = dec.header();
            ++versions[h.version];
            if (h.frame_ms() < 10 || h.frame_ms() > 200) throw std::runtime_error("Bildrate unplausibel");
            for (uint32_t a : h.audio_rate)
                if (a) throw std::runtime_error("Tonspur vorhanden");
            // Größenprobe: Kopf + Tabellen + Bäume + Bilder = Datei.
            const size_t n = h.frames + (h.has_ring_frame() ? 1 : 0);
            size_t total = kSmackerHeaderSize + 5 * n + h.trees_size;
            ByteView v = mf.view();
            for (size_t i = 0; i < n; ++i) total += v.read<uint32_t>(kSmackerHeaderSize + 4 * i) & ~3u;
            if (total == v.size) ++size_ok;
            for (size_t i = 0; i < n; ++i)
                if (v[kSmackerHeaderSize + 4 * n + i] & 1) ++palettes;
            // Alle Bilder, danach über das Ringbild zurück zu Bild 0.
            int decoded = 0;
            std::vector<uint8_t> first;
            Palette first_pal;
            while (dec.next_frame(false)) {
                if (decoded == 0) first = dec.image().pixels, first_pal = dec.palette();
                ++decoded;
                max_unused = std::max(max_unused, dec.last_unused_bits());
                if (dec.last_unused_bits() >= 32)
                    throw std::runtime_error("Bitstrom geht nicht auf: Bild " + std::to_string(dec.current_frame()));
            }
            if (decoded != dec.frame_count()) throw std::runtime_error("Bildzahl");
            frames += size_t(decoded);
            if (h.has_ring_frame()) {
                const std::vector<uint8_t> last = dec.image().pixels;
                const Palette last_pal = dec.palette();
                dec.next_frame(true);
                if (dec.current_frame() != 0) throw std::runtime_error("Ringbild führt nicht zu Bild 0");
                size_t same_last = 0;
                for (size_t i = 0; i < last.size(); ++i)
                    same_last += last_pal.color(last[i]) == dec.palette().color(dec.image().pixels[i]);
                max_unused = std::max(max_unused, dec.last_unused_bits());
                ++ring;
                // Das Ringbild ergibt wieder Bild 0 (gleiche Farben je Pixel).
                size_t same = 0;
                for (size_t i = 0; i < first.size(); ++i)
                    same += first_pal.color(first[i]) == dec.palette().color(dec.image().pixels[i]);
                const double frac = double(same) / double(first.size());
                ring_min = std::min(ring_min, frac);
                if (same >= same_last) ++ring_closer;
                if (same == first.size())
                    ++ring_equal;
                else if (frac < 0.9 && ++ring_diff_shown <= 5)
                    std::printf("     Ringbild ungleich Bild 0: %s (%.1f %% gleich)\n", f.c_str(), 100.0 * frac);
            }
            for (int k = 0; k < 4; ++k) blocks[k] += dec.block_stats()[k];
        } catch (const std::exception& e) {
            if (++bad <= 12) std::printf("     %s: %s\n", f.c_str(), e.what());
        }
    }
    std::printf(
        "     %zu Dateien, %zu Bilder, %zu mit Ringbild, %zu Paletten, Blöcke Mono %llu Voll %llu Leer %llu "
        "Füllung %llu, größter Bitrest %zu\n",
        files.size(), frames, ring, palettes, (unsigned long long)blocks[0], (unsigned long long)blocks[1],
        (unsigned long long)blocks[2], (unsigned long long)blocks[3], max_unused);
    check(files.size() == 362, "smk: 362 Dateien (" + std::to_string(files.size()) + ")");
    check(bad == 0, "smk: alle Bilder aller Dateien dekodiert (" + std::to_string(bad) + " Fehler)");
    check(versions.size() == 1 && versions.count(2), "smk: nur SMK2");
    check(size_ok == files.size(), "smk: Kopf, Tabellen, Bäume und Bilder ergeben genau die Dateigröße");
    check(max_unused < 32, "smk: Videobitstrom jedes Bilds geht bis auf weniger als 32 Bit auf");
    check(ring == 269, "smk: 269 Dateien mit Ringbild");
    // Smacker ist verlustbehaftet: das Ringbild führt nur ungefähr zu Bild 0 zurück (der Kodierer hat die Differenz
    // letztes -> erstes Bild eigenständig angenähert). Genau gleich in 182 Dateien; in den übrigen gleicht das
    // Ergebnis dem Ringbild, das ffmpeg 7.1.1 liefert (einmaliger Abgleich, docs/module-video.md).
    char ring_text[200];
    std::snprintf(ring_text, sizeof ring_text,
                  "smk: Ringbild führt zu Bild 0 zurück (%zu von %zu pixelgleich, %zu näher an Bild 0 als am letzten, "
                  "schlechteste %.1f %% gleich)",
                  ring_equal, ring, ring_closer, 100.0 * ring_min);
    check(ring_equal == 182, ring_text);
}

// Pins the decoded films to tests/data/smacker_frames.tsv, so that another decoder has to give the same frames.
// SILVER_SMACKER_HASHES=<file> writes the table there instead of comparing.
SILVER_TEST_DATA(smacker_frame_hashes) {
    GameData data(game_dir);
    std::string base = lower(data.path("x"));
    base.pop_back();
    std::map<std::string, std::string> found;  // path below silver/ -> "frames<TAB>hash"
    for (const std::string& f : data.find("smk")) {
        const std::string rel = lower(f).substr(base.size());
        try {
            found[rel] = frame_hash(f);
        } catch (const std::exception& e) {
            check(false, rel + ": " + e.what());
        }
    }
    if (const char* out = std::getenv("SILVER_SMACKER_HASHES")) {
        std::string table =
            "# GOG 1.23 German: path below silver/, frames, FNV-1a 64 of palette and pixels of all frames\n";
        for (const auto& [rel, value] : found) table += rel + "\t" + value + "\n";
        write_file(out, std::vector<uint8_t>(table.begin(), table.end()));
        check(!found.empty(), std::to_string(found.size()) + " films written to " + out);
        return;
    }
    // The table holds the films of one release, others may ship other ones: there a file on one side only is a note.
    const bool same_release = setup::check_game_dir(silver::test::widen(game_dir)).version == L"GOG 1.23 German";
    const auto one_sided = [&](const std::string& text) {
        if (same_release)
            check(false, text);
        else
            std::printf("     note: %s\n", text.c_str());
    };
    const std::vector<uint8_t> bytes = read_file(std::string(SILVER_SOURCE_DIR) + "/tests/data/smacker_frames.tsv");
    std::istringstream table(std::string(bytes.begin(), bytes.end()));
    size_t compared = 0, different = 0;
    for (std::string line; std::getline(table, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.front() == '#') continue;
        const size_t tab = line.find('\t');
        const std::string rel = line.substr(0, tab);
        const auto it = found.find(rel);
        if (it == found.end()) {
            one_sided(rel + ": in the table, not in the game");
            continue;
        }
        ++compared;
        if (tab == std::string::npos || line.substr(tab + 1) != it->second) {
            ++different;
            check(false, rel + ": frames differ from the table, now " + it->second);
        }
        found.erase(it);
    }
    for (const auto& kv : found) one_sided(kv.first + ": not in the table");
    check(compared > 300 && different == 0,
          "smk: " + std::to_string(compared) + " films compared, " + std::to_string(different) + " differ");
}

SILVER_TEST_DATA(smacker_known) {
    GameData data(game_dir);
    struct Known {
        const char* file;
        uint32_t w, h, frames;
        double ms;
        bool ring;
    };
    const Known known[] = {
        {"intro/silver2.smk", 640, 480, 100, 40.0, true},
        {"intro/boat2.smk", 224, 224, 550, 41.66, false},
        {"intro/boxrlo.smk", 656, 240, 129, 41.66, false},
        {"intro/eroom3.smk", 656, 240, 150, 41.66, false},
        {"intro/outroa.smk", 640, 224, 2039, 41.66, false},
        {"intro/spindown.smk", 640, 224, 110, 41.66, false},
        {"levels/gno/boilarea/boilbelt.smk", 72, 148, 12, 41.66, true},
    };
    for (const Known& k : known) {
        MappedFile mf(data.path(k.file));
        SmackerHeader h = parse_smacker_header(mf.view());
        check(h.width == k.w && h.height == k.h && h.frames == k.frames && std::fabs(h.frame_ms() - k.ms) < 0.01 &&
                  h.has_ring_frame() == k.ring,
              std::string(k.file) + ": " + std::to_string(h.width) + "x" + std::to_string(h.height) + ", " +
                  std::to_string(h.frames) + " Bilder, " + std::to_string(h.frame_ms()) + " ms");
    }
    // Erstes Bild von silver2 hat eine Palette und ist nicht einfarbig.
    MappedFile mf(data.path("intro/silver2.smk"));
    SmackerDecoder dec(mf.view());
    dec.next_frame();
    for (int i = 0; i < 30; ++i) dec.next_frame();
    std::map<uint8_t, int> colors;
    for (uint8_t p : dec.image().pixels) ++colors[p];
    check(colors.size() > 32, "silver2.smk Bild 30: " + std::to_string(colors.size()) + " Farben");
}

SILVER_TEST_DATA(avi_headers) {
    GameData data(game_dir);
    std::vector<std::string> files = data.find("avi");
    // Nur die Originale direkt unter silver/intro zählen. Gewandelte Fassungen (tools/convert_videos.py, Unterordner
    // intro/re-silver oder anderswo) prüft tests/test_video_convert.cpp.
    const std::string intro_dir = lower(data.path("intro/"));
    files.erase(std::remove_if(files.begin(), files.end(),
                               [&](const std::string& f) {
                                   const std::string l = lower(f);
                                   return l.compare(0, intro_dir.size(), intro_dir) != 0 ||
                                          l.find('/', intro_dir.size()) != std::string::npos;
                               }),
                files.end());
    check(files.size() == 4, "avi: 4 Dateien (" + std::to_string(files.size()) + ")");
    for (const std::string& f : files) {
        const std::string name = f.substr(f.find_last_of("/\\") + 1);
        try {
            MappedFile mf(f);
            AviFile avi = parse_avi(mf.view());
            check(avi.streams.size() == 2, name + ": 2 Ströme");
            const AviStream& v = avi.streams[0];
            const AviStream& a = avi.streams[1];
            check(v.type == "vids" && v.handler == "IV32" && v.bmp_compression == "IV32" && v.bmp_bit_count == 24,
                  name + ": Video Indeo 3.2 (IV32), 24 Bit");
            check(v.frames_per_second() == 25.0 && avi.header.micro_sec_per_frame == 40000, name + ": 25 Bilder/s");
            check(uint32_t(v.bmp_width) == avi.header.width && uint32_t(v.bmp_height) == avi.header.height &&
                      avi.header.width == 640 && (avi.header.height == 224 || avi.header.height == 480),
                  name + ": " + std::to_string(avi.header.width) + "x" + std::to_string(avi.header.height));
            check(v.chunks.size() == v.length && v.length == avi.header.total_frames,
                  name + ": " + std::to_string(v.chunks.size()) + " Videoblöcke = Bildzahl");
            check(avi.index_entries == v.chunks.size() + a.chunks.size(), name + ": idx1 zählt alle Datenblöcke");
            // Indeo-3-Bildkopf (eigener Befund, siehe docs/module-video.md): ab Byte 16 Version 32, ab Byte 28 Höhe
            // und Breite als u16.
            size_t indeo_ok = 0;
            for (const AviChunk& c : v.chunks) {
                if (c.size < 32) continue;
                ByteView d = mf.view().sub(c.offset, c.size);
                if (d.read<uint16_t>(16) == 32 && d.read<uint16_t>(28) == avi.header.height &&
                    d.read<uint16_t>(30) == avi.header.width)
                    ++indeo_ok;
            }
            check(indeo_ok > 0 && indeo_ok + 2 >= v.chunks.size(),
                  name + ": Indeo-Bildkopf (Version 32, Maße) in " + std::to_string(indeo_ok) + " Bildern");
            check(a.type == "auds" && a.wave_format == 0x11 && a.channels == 2 && a.bits_per_sample == 4 &&
                      a.samples_per_block == 1 + (a.block_align - 4 * a.channels) * 2 / a.channels,
                  name + ": Ton IMA ADPCM Stereo " + std::to_string(a.sample_rate) + " Hz, Block " +
                      std::to_string(a.block_align));
            // Ton vollständig dekodieren: Länge = Videolänge.
            AviAudioDecoder dec(mf.view(), a, 1);
            uint64_t sum = 0;
            int peak = 0;
            PcmCallback cb = [&](const PcmBlock& b) {
                for (size_t i = 0; i < b.frames * b.channels; ++i) peak = std::max(peak, std::abs(int(b.samples[i])));
                sum += b.frames;
            };
            while (dec.next(cb)) {
            }
            double audio_s = double(sum) / a.sample_rate;
            double video_s = v.length / v.frames_per_second();
            char buf[160];
            std::snprintf(buf, sizeof buf, "%s: Ton %.2f s, Video %.2f s, Spitze %d", name.c_str(), audio_s, video_s,
                          peak);
            check(std::fabs(audio_s - video_s) < 0.5 && peak > 1000, buf);
        } catch (const std::exception& e) {
            check(false, name + ": " + e.what());
        }
    }
}

SILVER_TEST(ima_adpcm_block) {
    // Kopf: Startwert 100, Index 0; Nibbles 0x7 (+), 0xf (-): Schritt 7 → diff = 0 + 7 + 3 + 1 = 11.
    const uint8_t block[] = {100, 0, 0, 0, 0xf7, 0x00, 0x00, 0x00};
    std::vector<int16_t> out;
    size_t n = decode_ima_adpcm_block({block, sizeof block}, 1, out);
    check(n == 9 && out.size() == 9, "IMA ADPCM: 1 + 8 Werte je Block");
    // 100 + 11 = 111, Index 0 + 8 = 8 (Schritt 16): diff = 2 + 16 + 8 + 4 = 30 → 81.
    check(out[0] == 100 && out[1] == 111 && out[2] == 81, "IMA ADPCM: Schritte nach der IMA-Tabelle");

    // A second block is appended, the samples of the first one stay.
    const std::vector<int16_t> first = out;
    n = decode_ima_adpcm_block({block, sizeof block}, 1, out);
    check(n == 9 && out.size() == 18, "IMA ADPCM: blocks append to the same vector");
    check(std::equal(first.begin(), first.end(), out.begin()), "IMA ADPCM: the first block stays");
}

SILVER_TEST(ms_adpcm_block) {
    // Mono, coefficient pair 1 (512, -256), delta 16, samples 100 and 90. Nibble 1: (100*512 - 90*256)/256 + 16 = 126;
    // nibble 0xf: (126*512 - 100*256)/256 - 16 = 136.
    const uint8_t block[] = {1, 16, 0, 100, 0, 90, 0, 0x1f};
    std::vector<int16_t> out;
    const size_t n = decode_ms_adpcm_block({block, sizeof block}, 1, out);
    check(n == 4 && out.size() == 4, "MS ADPCM: 2 + 2 samples per block");
    check(out[0] == 90 && out[1] == 100 && out[2] == 126 && out[3] == 136, "MS ADPCM: predictor and delta");
}

SILVER_TEST_DATA(room_anims) {
    GameData data(game_dir);
    const std::string levels = lower(data.path("levels/"));
    size_t calls = 0, with_pos = 0, resolved = 0, inside = 0, same_pal = 0, scripts = 0;
    double match_sum = 0;
    size_t match_n = 0, match_good = 0, match_best = 0, match_low = 0;
    std::map<std::string, bool> smk_used;
    for (const std::string& f : data.find("smk"))
        if (lower(f).find(levels) == 0) smk_used[lower(f)] = false;
    for (const std::string& room : list_rooms(data)) {
        const std::string name = room.substr(room.find('/') + 1);
        std::string rel = "levels/";
        rel += room;
        rel += "/";
        rel += name;
        const std::string sct = data.path(rel + ".sct");
        if (!file_exists(sct)) continue;
        ++scripts;
        std::vector<uint8_t> sfile = read_file(sct);
        ScriptFile script = parse_script(view(sfile));
        std::vector<RoomAnimPlacement> anims = find_room_anims(script);
        if (anims.empty()) continue;
        std::unique_ptr<RoomPak> pak;
        std::vector<uint8_t> pfile;
        for (const RoomAnimPlacement& a : anims) {
            ++calls;
            const std::string smk = data.path("levels/" + room + "/" + a.name + ".smk");
            if (!file_exists(smk)) continue;
            ++resolved;
            smk_used[lower(smk)] = true;
            if (a.x < 0 || a.y < 0) continue;
            ++with_pos;
            if (!pak) {
                pfile = read_file(data.room_pak(room));
                pak.reset(new RoomPak(parse_room_pak(view(pfile))));
            }
            MappedFile mf(smk);
            SmackerDecoder dec(mf.view());
            dec.next_frame();
            const IndexedImage& bg = pak->background.image;
            if (a.x + dec.width() > bg.width || a.y + dec.display_height() > bg.height) {
                if (inside + 5 > with_pos)
                    std::printf("     außerhalb: %s %s bei %d,%d (%dx%d, Hintergrund %dx%d)\n", room.c_str(),
                                a.name.c_str(), a.x, a.y, dec.width(), dec.display_height(), bg.width, bg.height);
                continue;
            }
            ++inside;
            // Palette: SMK hat 6 Bit je Kanal, Raum 8 Bit. Gleich, wenn alle 256 Farben auf 4 genau passen.
            bool pal_same = true;
            for (int i = 0; i < 768; ++i)
                pal_same = pal_same && std::abs(int(dec.palette().rgb[i]) - int(pak->background.palette.rgb[i])) <= 4;
            if (pal_same) ++same_pal;
            // Anteil der Pixel des ersten Bilds, deren Farbe (je Kanal auf 12 genau) dem Hintergrund an der Stelle
            // gleicht; dazu dieselbe Zahl für alle Verschiebungen bis 6 Pixel: die Lage aus dem Skript muss die
            // beste sein.
            auto match = [&](int dx, int dy) {
                size_t same = 0, total = 0;
                for (int y = 0; y < dec.display_height(); y += 2) {
                    int by = a.y + y + dy;
                    if (by < 0 || by >= bg.height) continue;
                    for (int x = 0; x < dec.width(); x += 2) {
                        int bx = a.x + x + dx;
                        if (bx < 0 || bx >= bg.width) continue;
                        uint32_t c1 = dec.palette().color(dec.image().pixels[size_t(y) * dec.width() + x]);
                        uint32_t c2 = pak->background.palette.color(bg.pixels[size_t(by) * bg.width + bx]);
                        bool eq = true;
                        for (int k = 0; k < 24; k += 8)
                            eq = eq && std::abs(int((c1 >> k) & 0xff) - int((c2 >> k) & 0xff)) <= 12;
                        same += eq;
                        ++total;
                    }
                }
                return total ? double(same) / double(total) : 0.0;
            };
            const double frac = match(0, 0);
            bool best = true;
            for (int dy = -6; dy <= 6 && best; ++dy)
                for (int dx = -6; dx <= 6 && best; ++dx)
                    if ((dx || dy) && match(dx, dy) > frac) best = false;
            match_sum += frac;
            ++match_n;
            if (best && frac > 0) ++match_best;
            if (frac >= 0.5)
                ++match_good;
            else if (++match_low <= 8)
                std::printf("     wenig gleich: %s %s bei %d,%d: %.0f %%%s\n", room.c_str(), a.name.c_str(), a.x, a.y,
                            100 * frac, best ? "" : " (Nachbarlage besser)");
        }
    }
    size_t used = 0;
    size_t unused_shown = 0;
    for (auto& kv : smk_used) {
        used += kv.second;
        if (!kv.second && ++unused_shown <= 40) std::printf("     ohne Aufruf: %s\n", kv.first.c_str());
    }
    std::printf(
        "     %zu Raumskripte, %zu Aufrufe play_2d_anim, %zu mit SMK im Raumordner, %zu mit Lage, %zu im "
        "Hintergrund, %zu mit Raumpalette, Pixel gleich im Mittel %.0f %%, %zu von %zu über 50 %%; "
        "%zu mit bester Lage; %zu von %zu Raum-SMK benutzt\n",
        scripts, calls, resolved, with_pos, inside, same_pal, match_n ? 100.0 * match_sum / match_n : 0.0, match_good,
        match_n, match_best, used, smk_used.size());
    // Jeder Raumordner einmal (list_rooms seit der Navigation ohne Doppelte für rep1.pak usw.).
    check(calls == 325 && resolved == calls && with_pos == calls,
          "room_anims: 325 Aufrufe play_2d_anim, alle mit SMK im Raumordner und SMACKER_X/Y davor");
    // 38 Raum-SMK nennt kein Skript (darunter "old*" und solche mit dem Namen des Raums); Verwendung offen.
    check(smk_used.size() == 356 && used == 318, "room_anims: 318 der 356 SMK unter levels/ werden abgespielt");
    check(inside == with_pos, "room_anims: alle Lagen liegen ganz im Hintergrund");
    check(match_n > 0 && match_good * 10 >= match_n * 9, "room_anims: mindestens 90 % gleichen dem Hintergrund");
    check(match_best * 10 >= match_n * 9, "room_anims: bei mindestens 90 % ist die Skriptlage die beste Lage");
}

// Zusatzsätze der Verdeckung (Abschnitt 3, docs/module-room.md) gegen die Raumanimationen desselben Raums.
SILVER_TEST_DATA(room_anim_occlusion_sets) {
    GameData data(game_dir);
    std::vector<std::string> rooms = list_rooms(data);  // nennt Räume mit rep1.pak doppelt
    rooms.erase(std::unique(rooms.begin(), rooms.end()), rooms.end());
    int relations[4] = {}, rooms_with_sets = 0, frame_count_matches = 0;
    for (const std::string& room : rooms) {
        if (!file_exists(data.room_pak(room))) continue;  // rain/scaledn1 hat nur rep1.pak
        std::vector<uint8_t> pfile = read_file(data.room_pak(room));
        RoomPak pak = parse_room_pak(view(pfile));
        RoomOcclusion occ = parse_room_occlusion(pak.sections[3]);
        if (occ.sets.empty()) continue;
        std::map<std::string, int> rects;
        for (const OcclusionSet& s : occ.sets) {
            char buf[64];
            std::snprintf(buf, sizeof buf, "%d,%d %dx%d", s.tile_x * 32, s.tile_y * 32, s.tiles_w * 32, s.tiles_h * 32);
            ++rects[buf];
        }
        std::printf("     %s: %zu Sätze:", room.c_str(), occ.sets.size());
        for (auto& kv : rects) std::printf(" [%s] x%d", kv.first.c_str(), kv.second);
        std::printf("\n");
        const std::string name = room.substr(room.find('/') + 1);
        std::string sct_rel = "levels/";
        sct_rel += room;
        sct_rel += "/";
        sct_rel += name;
        const std::string sct = data.path(sct_rel + ".sct");
        if (!file_exists(sct)) continue;
        std::vector<uint8_t> sfile = read_file(sct);
        ScriptFile script = parse_script(view(sfile));
        std::vector<RoomAnimPlacement> anims = find_room_anims(script);
        const int bg_w = pak.background.image.width, bg_h = pak.background.image.height;
        for (const RoomAnimPlacement& a : anims) {
            MappedFile mf(data.path("levels/" + room + "/" + a.name + ".smk"));
            SmackerHeader h = parse_smacker_header(mf.view());
            std::printf("       %s bei %d,%d %ux%u, %u Bilder\n", a.name.c_str(), a.x, a.y, h.width, h.height,
                        h.frames);
        }
        // Je Rechteck der Sätze: die beste Beziehung zu einer Animation des Raums. "genau": das Rechteck ist der
        // auf 32er-Kacheln erweiterte Umriss der Animation (am Hintergrund beschnitten), "enthält", "berührt".
        for (auto& kv : rects) {
            int sx, sy, sw, sh;
            std::sscanf(kv.first.c_str(), "%d,%d %dx%d", &sx, &sy, &sw, &sh);
            int best = 0;
            for (const RoomAnimPlacement& a : anims) {
                MappedFile mf(data.path("levels/" + room + "/" + a.name + ".smk"));
                SmackerHeader h = parse_smacker_header(mf.view());
                const int x0 = a.x, y0 = a.y;
                const int x1 = std::min(a.x + int(h.width), bg_w), y1 = std::min(a.y + int(h.height), bg_h);
                const int tx0 = x0 / 32 * 32, ty0 = y0 / 32 * 32;
                const int tx1 = std::min((x1 + 31) / 32 * 32, (bg_w + 31) / 32 * 32);
                const int ty1 = std::min((y1 + 31) / 32 * 32, (bg_h + 31) / 32 * 32);
                int rel = 0;
                if (sx < x1 && x0 < sx + sw && sy < y1 && y0 < sy + sh) rel = 1;
                if (sx <= x0 && sy <= y0 && x1 <= sx + sw && y1 <= sy + sh) rel = 2;
                if (sx == tx0 && sy == ty0 && sx + sw == tx1 && sy + sh == ty1) rel = 3;
                best = std::max(best, rel);
            }
            ++relations[best];
        }
        if (occ.sets.size() > 1) {
            for (const RoomAnimPlacement& a : anims) {
                MappedFile mf(data.path("levels/" + room + "/" + a.name + ".smk"));
                if (parse_smacker_header(mf.view()).frames == occ.sets.size()) ++frame_count_matches;
            }
        }
        ++rooms_with_sets;
    }
    std::printf(
        "     %d Räume mit Sätzen, Rechtecke: %d genau Kachelumriss einer Animation, %d enthalten eine, "
        "%d berühren eine, %d ohne Bezug; Satzzahl = Bildzahl: %d\n",
        rooms_with_sets, relations[3], relations[2], relations[1], relations[0], frame_count_matches);
    check(rooms_with_sets == 12, "Zusatzsätze in 12 Räumen");
    check(relations[0] == 0, "jedes Rechteck der Zusatzsätze berührt eine Raumanimation an ihrer Skriptlage");
    check(relations[3] >= 9, "mindestens 9 Rechtecke sind genau der Kachelumriss einer Raumanimation");
    check(frame_count_matches == 1, "gno/courtyrd: 19 Sätze für die 19 Bilder von courtyrd.smk");
}

// Hilfsfall für den Abgleich mit einem fremden Dekoder (docs/module-video.md): nur mit Umgebungsvariablen
// SILVER_SMK_DUMP=<datei relativ zu silver/> und SILVER_SMK_DUMP_OUT=<ziel>. Schreibt alle Bilder in Kopfgröße
// als RGB24 hintereinander, bei Filmen mit Ringbild dieses als letztes.
SILVER_TEST(smacker_dump) {
    const char* rel = std::getenv("SILVER_SMK_DUMP");
    const char* out = std::getenv("SILVER_SMK_DUMP_OUT");
    if (!rel || !out) return;
    GameData data(game_dir);
    MappedFile mf(data.path(rel));
    SmackerDecoder dec(mf.view());
    std::vector<uint8_t> rgb;
    auto append = [&]() {
        for (uint8_t p : dec.raw_image().pixels) {
            const uint8_t* c = dec.palette().rgb + p * 3;
            rgb.insert(rgb.end(), c, c + 3);
        }
    };
    while (dec.next_frame(false)) append();
    if (dec.header().has_ring_frame() && dec.next_frame(true)) append();  // Ringbild als letztes Bild
    write_file(out, rgb);
    check(true, std::string(rel) + ": " + std::to_string(dec.frame_count()) + " Bilder nach " + out);
}
