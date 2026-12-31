// Gewandelte Filme (tools/convert_videos.py): JPEG-Dekoder an selbst gebauten Bildern, AVI-Leser und Bild/Ton
// der gewandelten Fassungen gegen die Originale, Tonbrücke zum Mischer ohne Gerät. Belege: docs/module-video.md.
// Läuft ohne ffmpeg; fehlen die gewandelten Dateien, werden die Fälle dazu mit Hinweis übersprungen.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

#include "platform/clock.h"
#include "platform/os.h"

#include "assets/game_data.h"
#include "audio/sound_category.h"
#include "check.h"
#include "core/file.h"
#include "video/avi.h"
#include "video/converted_video.h"
#include "video/jpeg.h"
#include "video/theora_film.h"
#include "video/video_audio.h"

using namespace silver;
using silver::test::check;

namespace {

// ---------------------------------------------------------------------------------------------------------------
// Kleiner Baseline-JPEG-Schreiber nur für die Gegenprobe: Huffman-Codes nach T.81 Anhang C, Koeffizienten als
// (Kategorie, Bits) wie in F.1.2. Die erwarteten Bildpunkte rechnet der Test mit der IDCT-Formel aus A.3.3 in
// double nach, unabhängig vom Festkomma-Weg des Dekoders.

struct HuffSpec {
    uint8_t counts[17] = {};
    std::vector<uint8_t> values;
    uint16_t code[256] = {};
    uint8_t len[256] = {};
    void build() {
        int code_v = 0;
        size_t k = 0;
        for (int l = 1; l <= 16; ++l) {
            for (int i = 0; i < counts[l]; ++i, ++k, ++code_v) {
                code[values[k]] = uint16_t(code_v);
                len[values[k]] = uint8_t(l);
            }
            code_v <<= 1;
        }
    }
};

struct BitWriter {
    std::vector<uint8_t>& out;
    uint32_t acc = 0;
    int n = 0;
    void put(uint32_t v, int bits) {
        for (int i = bits - 1; i >= 0; --i) {
            acc = (acc << 1) | ((v >> i) & 1);
            if (++n == 8) {
                out.push_back(uint8_t(acc));
                if (uint8_t(acc) == 0xFF) out.push_back(0x00);  // Bytestopfen (F.1.2.3)
                acc = 0;
                n = 0;
            }
        }
    }
    void flush() {
        while (n) put(1, 1);  // mit 1-Bits auffüllen
    }
};

int category(int v) {
    int a = std::abs(v), s = 0;
    while (a) ++s, a >>= 1;
    return s;
}

// Block in Zickzack-Folge (zz[0] = DC als Koeffizient vor der Quantisierung geteilt, also der gespeicherte Wert).
void put_block(BitWriter& w, const HuffSpec& dc, const HuffSpec& ac, const int* zz, int& pred) {
    const int diff = zz[0] - pred;
    pred = zz[0];
    const int s = category(diff);
    w.put(dc.code[s], dc.len[s]);
    if (s) w.put(uint32_t(diff < 0 ? diff + (1 << s) - 1 : diff), s);
    int run = 0;
    for (int k = 1; k < 64; ++k) {
        if (zz[k] == 0) {
            ++run;
            continue;
        }
        while (run > 15) {
            w.put(ac.code[0xF0], ac.len[0xF0]);
            run -= 16;
        }
        const int sz = category(zz[k]);
        const uint8_t rs = uint8_t(run << 4 | sz);
        if (!ac.len[rs]) throw std::runtime_error("Testschreiber: AC-Symbol fehlt in der Tabelle");
        w.put(ac.code[rs], ac.len[rs]);
        w.put(uint32_t(zz[k] < 0 ? zz[k] + (1 << sz) - 1 : zz[k]), sz);
        run = 0;
    }
    if (run) w.put(ac.code[0x00], ac.len[0x00]);
}

void segment(std::vector<uint8_t>& out, uint8_t marker, const std::vector<uint8_t>& body) {
    out.push_back(0xFF);
    out.push_back(marker);
    const size_t n = body.size() + 2;
    out.push_back(uint8_t(n >> 8));
    out.push_back(uint8_t(n));
    out.insert(out.end(), body.begin(), body.end());
}

// Zickzack-Lage k -> (Zeile, Spalte), unabhängig vom Dekoder aus der Diagonalregel.
void zigzag_pos(int k, int& row, int& col) {
    int i = 0;
    for (int d = 0; d < 15; ++d)
        for (int j = 0; j <= d; ++j) {
            int r = (d % 2 == 0) ? d - j : j, c = d - r;
            if (r < 8 && c < 8 && i++ == k) {
                row = r, col = c;
                return;
            }
        }
}

// Erwartete Abtastwerte eines Blocks: f(x,y) = 1/4 Summe C(u) C(v) F(v,u) cos((2x+1)u pi/16) cos((2y+1)v pi/16) + 128.
void expected_block(const int* zz, int q, double out[64]) {
    double F[8][8] = {};
    for (int k = 0; k < 64; ++k) {
        int r, c;
        zigzag_pos(k, r, c);
        F[r][c] = double(zz[k]) * q;
    }
    const double pi = 3.14159265358979323846;
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x) {
            double s = 0;
            for (int v = 0; v < 8; ++v)
                for (int u = 0; u < 8; ++u)
                    s += (u ? 1 : std::sqrt(0.5)) * (v ? 1 : std::sqrt(0.5)) * F[v][u] *
                         std::cos((2 * x + 1) * u * pi / 16) * std::cos((2 * y + 1) * v * pi / 16);
            out[y * 8 + x] = std::min(255.0, std::max(0.0, s / 4 + 128));
        }
}

struct TestJpeg {
    HuffSpec dc, ac;
    TestJpeg() {
        dc.counts[4] = 12;  // Kategorien 0..11 je 4 Bit
        for (int i = 0; i < 12; ++i) dc.values.push_back(uint8_t(i));
        // AC: Blockende, ZRL, Lauf 0..3 mit Größe 1..6: 2 + 24 Symbole zu 5 Bit
        ac.values = {0x00, 0xF0};
        for (int r = 0; r < 4; ++r)
            for (int s = 1; s <= 6; ++s) ac.values.push_back(uint8_t(r << 4 | s));
        ac.counts[5] = uint8_t(ac.values.size());
        dc.build();
        ac.build();
    }
    std::vector<uint8_t> dht(int tc, int th, const HuffSpec& h) const {
        std::vector<uint8_t> b{uint8_t(tc << 4 | th)};
        for (int l = 1; l <= 16; ++l) b.push_back(h.counts[l]);
        b.insert(b.end(), h.values.begin(), h.values.end());
        return b;
    }
};

ByteView view(const std::vector<uint8_t>& v) {
    return {v.data(), v.size()};
}

uint8_t px_r(uint32_t p) {
    return uint8_t(p >> 16);
}
uint8_t px_g(uint32_t p) {
    return uint8_t(p >> 8);
}
uint8_t px_b(uint32_t p) {
    return uint8_t(p);
}

}  // namespace

SILVER_TEST(video_convert_jpeg_gray) {
    // 8x8 Graustufen, ein Block: DC 40 mit Quantisierer 2 ergibt 128 + 80/8 = 138 überall; mit einem AC-Wert
    // (Zickzack 1 = Zeile 0, Spalte 1) eine waagrechte Kosinuswelle.
    TestJpeg t;
    for (int variant = 0; variant < 2; ++variant) {
        int zz[64] = {40};
        if (variant) zz[1] = -20, zz[2] = 7, zz[5] = 3;
        std::vector<uint8_t> j{0xFF, 0xD8};
        segment(j, 0xE0, {'J', 'F', 'I', 'F', 0, 1, 2, 0, 0, 1, 0, 1, 0, 0});  // APP0 wird übersprungen
        segment(j, 0xFE, {'t', 'e', 's', 't'});                                // COM ebenso
        std::vector<uint8_t> dqt{0x00};
        dqt.insert(dqt.end(), 64, 2);
        segment(j, 0xDB, dqt);
        segment(j, 0xC0, {8, 0, 8, 0, 8, 1, 1, 0x11, 0});
        segment(j, 0xC4, t.dht(0, 0, t.dc));
        segment(j, 0xC4, t.dht(1, 0, t.ac));
        segment(j, 0xDA, {1, 1, 0x00, 0, 63, 0});
        BitWriter w{j};
        int pred = 0;
        put_block(w, t.dc, t.ac, zz, pred);
        w.flush();
        j.push_back(0xFF);
        j.push_back(0xD9);
        JpegDecoder d;
        std::vector<uint32_t> out;
        d.decode(view(j), out);
        double ref[64];
        expected_block(zz, 2, ref);
        int worst = 0;
        for (int i = 0; i < 64; ++i) {
            const int g = px_g(out[size_t(i)]);
            worst = std::max(worst, std::abs(g - int(std::floor(ref[i] + 0.5))));
            if (px_r(out[size_t(i)]) != g || px_b(out[size_t(i)]) != g) worst = 99;
        }
        check(d.width() == 8 && d.height() == 8 && d.components() == 1 && out.size() == 64,
              "JPEG grau: 8x8, 1 Komponente");
        check(worst <= 1, std::string("JPEG grau ") + (variant ? "mit AC" : "nur DC") +
                              ": größte Abweichung zur IDCT-Formel " + std::to_string(worst) + " (höchstens 1)");
        if (!variant) check(out[0] == 0x8A8A8Au && out[63] == 0x8A8A8Au, "JPEG grau: DC 40 x 2 ergibt 138");
    }
}

SILVER_TEST(video_convert_jpeg_color) {
    // 32x16 in YCbCr 4:2:0 (Y 2x2, Cb und Cr 1x1) wie die gewandelten Filme, zwei MCU mit Restart-Intervall 1:
    // ohne Rücksetzen der DC-Vorhersage am RST0 käme die zweite MCU anders heraus. AC-Läufe mit ZRL.
    TestJpeg t;
    int y[4][64] = {{40}, {40}, {-30}, {10}};
    y[1][1] = 20;
    y[2][4] = -7;
    y[2][6] = 2;
    y[3][20] = 5;   // Lauf 19 = ZRL + Lauf 3
    y[3][40] = -3;  // Lauf 19
    int cb[64] = {-10}, cr[64] = {24};
    cb[1] = 4;
    std::vector<uint8_t> j{0xFF, 0xD8};
    std::vector<uint8_t> dqt{0x00};
    dqt.insert(dqt.end(), 64, 2);
    dqt.push_back(0x11);  // Tabelle 1 in 16 Bit, alle 1
    for (int i = 0; i < 64; ++i) dqt.push_back(0), dqt.push_back(1);
    segment(j, 0xDB, dqt);
    segment(j, 0xC0, {8, 0, 16, 0, 32, 3, 1, 0x22, 0, 2, 0x11, 1, 3, 0x11, 1});
    std::vector<uint8_t> dht = t.dht(0, 0, t.dc), ac = t.dht(1, 1, t.ac);
    dht.insert(dht.end(), ac.begin(), ac.end());  // zwei Tabellen in einem Segment
    segment(j, 0xC4, dht);
    segment(j, 0xDD, {0, 1});
    segment(j, 0xDA, {3, 1, 0x01, 2, 0x01, 3, 0x01, 0, 63, 0});
    for (int mcu = 0; mcu < 2; ++mcu) {
        BitWriter w{j};
        int py = 0, pb = 0, pr = 0;  // Vorhersagen beginnen nach jedem Restart bei 0
        for (int b = 0; b < 4; ++b) put_block(w, t.dc, t.ac, y[b], py);
        put_block(w, t.dc, t.ac, cb, pb);
        put_block(w, t.dc, t.ac, cr, pr);
        w.flush();
        if (mcu == 0) j.push_back(0xFF), j.push_back(0xD0);
    }
    j.push_back(0xFF);
    j.push_back(0xD9);
    JpegDecoder d;
    std::vector<uint32_t> out;
    d.decode(view(j), out);
    check(d.width() == 32 && d.height() == 16 && d.components() == 3 && d.sampling_h(0) == 2 && d.sampling_v(0) == 2,
          "JPEG Farbe: 32x16, 3 Komponenten, Y 2x2");
    double ry[4][64], rb[64], rr[64];
    for (int b = 0; b < 4; ++b) expected_block(y[b], 2, ry[b]);
    expected_block(cb, 1, rb);
    expected_block(cr, 1, rr);
    int worst = 0;
    bool same_mcu = true;
    for (int py = 0; py < 16; ++py) {
        for (int px = 0; px < 32; ++px) {
            const int lx = px % 16;  // Lage in der MCU
            const int blk = (py / 8) * 2 + lx / 8;
            const double Y = ry[blk][(py % 8) * 8 + lx % 8];
            const double B = rb[(py / 2) * 8 + lx / 2] - 128, R = rr[(py / 2) * 8 + lx / 2] - 128;
            const double er = Y + 1.402 * R, eg = Y - 0.344136 * B - 0.714136 * R, eb = Y + 1.772 * B;
            const uint32_t p = out[size_t(py) * 32 + size_t(px)];
            auto dev = [](double e, int v) {
                return std::abs(int(std::floor(std::min(255.0, std::max(0.0, e)) + 0.5)) - v);
            };
            worst = std::max({worst, dev(er, px_r(p)), dev(eg, px_g(p)), dev(eb, px_b(p))});
            if (px >= 16 && p != out[size_t(py) * 32 + size_t(px - 16)]) same_mcu = false;
        }
    }
    check(worst <= 2, "JPEG Farbe: größte Abweichung zur Formel " + std::to_string(worst) + " (höchstens 2)");
    check(same_mcu, "JPEG Farbe: zweite MCU nach RST0 gleich der ersten (DC-Vorhersage zurückgesetzt)");
}

SILVER_TEST(video_convert_jpeg_errors) {
    JpegDecoder d;
    std::vector<uint32_t> out;
    auto throws = [&](const std::vector<uint8_t>& j) {
        try {
            d.decode(view(j), out);
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    check(throws({0x00, 0x01, 0x02, 0x03}), "JPEG: ohne SOI abgelehnt");
    std::vector<uint8_t> prog{0xFF, 0xD8};
    segment(prog, 0xC2, {8, 0, 8, 0, 8, 1, 1, 0x11, 0});
    check(throws(prog), "JPEG: progressiv (SOF2) abgelehnt");
    std::vector<uint8_t> nohuff{0xFF, 0xD8};
    std::vector<uint8_t> dqt{0x00};
    dqt.insert(dqt.end(), 64, 1);
    segment(nohuff, 0xDB, dqt);
    segment(nohuff, 0xC0, {8, 0, 8, 0, 8, 1, 1, 0x11, 0});
    segment(nohuff, 0xDA, {1, 1, 0x00, 0, 63, 0});
    JpegDecoder fresh;
    bool t = false;
    try {
        fresh.decode(view(nohuff), out);
    } catch (const std::exception&) {
        t = true;
    }
    check(t, "JPEG: Scan ohne Huffman-Tabelle abgelehnt");
}

SILVER_TEST(video_convert_path) {
    GameData data(game_dir);
    const std::string p = converted_video_path(data, "intro/intro.avi");
    check(p == data.path("intro/re-silver/intro.avi"), "gewandelte Fassung liegt unter intro/re-silver: " + p);
    check(converted_video_path(data, "intro\\out2.avi", "D:/filme") == join_path("D:/filme", "out2.avi"),
          "eigener Ordner: <ordner>/<name>.avi");
}

namespace {

struct ConvertedFilm {
    const char* name;
    size_t frames;
    int width, height;
};
const ConvertedFilm kFilms[] = {
    {"intro", 10908, 640, 224}, {"info", 185, 640, 480}, {"out2", 1433, 640, 224}, {"outcomp", 883, 640, 224}};

uint64_t fnv(uint64_t h, const int16_t* s, size_t n) {
    for (size_t i = 0; i < n; ++i) {
        h ^= uint16_t(s[i]);
        h *= 1099511628211ull;
    }
    return h;
}

// Ganzen Ton eines Stroms dekodieren: Zahl der Abtastpunkte und FNV-1a über alle Werte.
std::pair<uint64_t, uint64_t> audio_hash(ByteView file, const AviStream& s) {
    AviAudioDecoder dec(file, s, 0);
    uint64_t frames = 0, h = 1469598103934665603ull;
    while (dec.next([&](const PcmBlock& b) {
        frames += b.frames;
        h = fnv(h, b.samples, b.frames * size_t(b.channels));
    })) {
    }
    return {frames, h};
}

}  // namespace

SILVER_TEST(video_convert_files) {
    GameData data(game_dir);
    for (const ConvertedFilm& f : kFilms) {
        const std::string rel = std::string("intro/") + f.name + ".avi";
        const std::string conv = converted_video_path(data, rel);
        if (!file_exists(conv)) {
            std::printf("     übersprungen: %s fehlt (tools/convert_videos.py nicht gelaufen)\n", conv.c_str());
            continue;
        }
        try {
            MappedFile orig_file(data.path(rel)), conv_file(conv);
            const AviFile orig = parse_avi(orig_file.view());
            MjpegAvi m(conv_file.view());
            const AviStream& v = m.video();
            check(m.frame_count() == f.frames && m.frame_count() == orig.streams[0].chunks.size() &&
                      m.width() == f.width && m.height() == f.height && v.frames_per_second() == 25.0,
                  std::string(f.name) + ": MJPEG " + std::to_string(m.width()) + "x" + std::to_string(m.height()) +
                      ", " + std::to_string(m.frame_count()) + " Bilder wie das Original, 25/s");
            // Alle Bilder dekodieren, Zeit messen.
            const double t0 = now_seconds();
            size_t ok = 0;
            uint64_t luma = 0;
            for (size_t i = 0; i < m.frame_count(); ++i) {
                const std::vector<uint32_t>& px = m.frame(i);
                if (px.size() == size_t(f.width) * size_t(f.height)) ++ok;
                luma += px_g(px[px.size() / 2]);
            }
            const double ms = (now_seconds() - t0) * 1000.0 / double(m.frame_count());
            char buf[200];
            std::snprintf(buf, sizeof buf, "%s: alle %zu Bilder dekodiert, %.2f ms je Bild, Abtastung %dx%d/%dx%d",
                          f.name, ok, ms, m.decoder().sampling_h(0), m.decoder().sampling_v(0),
                          m.decoder().sampling_h(1), m.decoder().sampling_v(1));
            check(ok == m.frame_count() && m.decoder().components() == 3, buf);
            // Ton: kopiert, also Wert für Wert gleich dem Original.
            check(m.audio_stream() >= 0, std::string(f.name) + ": Tonstrom vorhanden");
            if (m.audio_stream() < 0) continue;
            const AviStream& ca = m.avi().streams[size_t(m.audio_stream())];
            const AviStream& oa = orig.streams[1];
            const auto ch = audio_hash(conv_file.view(), ca), oh = audio_hash(orig_file.view(), oa);
            std::snprintf(buf, sizeof buf,
                          "%s: Ton IMA ADPCM %u Hz, %llu Abtastpunkte, gleich dem Original (%zu statt %zu Blöcke)",
                          f.name, ca.sample_rate, (unsigned long long)ch.first, ca.chunks.size(), oa.chunks.size());
            check(ca.wave_format == 0x11 && ca.sample_rate == oa.sample_rate && ch == oh, buf);
        } catch (const std::exception& e) {
            check(false, std::string(f.name) + ": " + e.what());
        }
    }
}

namespace {

// Gegenprobe zum Original: Mittelwerte (R, G, B) von 4 x 2 gleich großen Feldern einzelner Bilder, einmalig mit
// ffmpeg 7.1.1 aus den Indeo-Originalen gerechnet (Bild N als rgb24 über den select-Filter,
// Skript im Scratchpad, docs/module-video.md). Prüft Wandlung und Dekoder zusammen gegen das Original.
struct Reference {
    const char* name;
    size_t frame;
    uint8_t mean[8][3];  // Felder zeilenweise
};
const Reference kReference[] = {
    {"intro",
     75,
     {{42, 48, 38}, {58, 57, 34}, {20, 18, 14}, {21, 21, 15}, {40, 49, 43}, {42, 51, 42}, {19, 18, 16}, {18, 17, 12}}},
    {"intro",
     2500,
     {{6, 15, 20}, {7, 15, 20}, {7, 15, 20}, {6, 15, 20}, {10, 19, 24}, {10, 20, 25}, {10, 20, 25}, {9, 19, 24}}},
    {"intro",
     5454,
     {{66, 59, 45}, {61, 54, 42}, {31, 24, 17}, {21, 21, 17}, {52, 46, 22}, {54, 49, 25}, {56, 52, 27}, {36, 36, 23}}},
    {"intro",
     10800,
     {{88, 1, 1}, {39, 17, 25}, {52, 3, 4}, {94, 1, 1}, {58, 1, 1}, {19, 17, 25}, {39, 0, 1}, {60, 1, 1}}},
    {"info",
     92,
     {{248, 248, 248},
      {205, 205, 205},
      {223, 223, 223},
      {253, 253, 253},
      {253, 253, 253},
      {251, 251, 251},
      {250, 250, 250},
      {253, 253, 253}}},
    {"out2",
     716,
     {{19, 32, 34}, {16, 21, 22}, {7, 6, 5}, {6, 5, 3}, {10, 14, 15}, {13, 19, 21}, {13, 17, 19}, {7, 6, 4}}},
    {"outcomp",
     441,
     {{44, 47, 28}, {50, 58, 41}, {52, 63, 44}, {35, 39, 20}, {29, 32, 14}, {31, 38, 20}, {27, 33, 16}, {28, 32, 14}}},
};

}  // namespace

namespace {

// Largest deviation of the 4 x 2 field means of a picture from the reference of the Indeo original.
void check_reference(FilmPicture& film, const Reference& r, const char* source) {
    const std::vector<uint32_t>& px = film.frame(r.frame);
    const int fw = film.width() / 4, fh = film.height() / 2;
    int worst = 0;
    for (int f = 0; f < 8; ++f) {
        const int x0 = (f % 4) * fw, y0 = (f / 4) * fh;
        double s[3] = {};
        for (int y = y0; y < y0 + fh; ++y)
            for (int x = x0; x < x0 + fw; ++x) {
                const uint32_t p = px[size_t(y) * size_t(film.width()) + size_t(x)];
                s[0] += px_r(p), s[1] += px_g(p), s[2] += px_b(p);
            }
        for (int c = 0; c < 3; ++c)
            worst = std::max(worst, std::abs(int(std::floor(s[c] / (fw * fh) + 0.5)) - int(r.mean[f][c])));
    }
    check(worst <= 4, std::string(r.name) + " Bild " + std::to_string(r.frame) + " (" + source +
                          "): Feldmittel wie das Indeo-Original, größte Abweichung " + std::to_string(worst) +
                          " (höchstens 4)");
}

}  // namespace

SILVER_TEST(video_convert_reference) {
    const GameData data(game_dir);
    for (const Reference& r : kReference) {
        const std::string conv = converted_video_path(data, std::string("intro/") + r.name + ".avi");
        if (!file_exists(conv)) {
            std::printf("     übersprungen: %s fehlt\n", conv.c_str());
            continue;
        }
        const MappedFile file(conv);
        MjpegAvi m(file.view());
        check_reference(m, r, "MJPEG");
    }
}

// The .ogv of the GOG releases: fits its AVI and shows the same picture. Reference values are those of the German
// release, other languages have other pictures at these frame numbers.
SILVER_TEST_DATA(video_theora_files) {
    const GameData data(game_dir);
    for (const ConvertedFilm& f : kFilms) {
        const std::string ogv = data.path(std::string("intro/") + f.name + ".ogv");
        if (!file_exists(ogv)) {
            std::printf("     übersprungen: %s fehlt (keine GOG-Fassung)\n", ogv.c_str());
            continue;
        }
        const MappedFile file(ogv), orig_file(data.path(std::string("intro/") + f.name + ".avi"));
        const size_t orig = parse_avi(orig_file.view()).streams[0].chunks.size();
        TheoraFilm film(file.view());
        check(film.width() == f.width && film.height() == f.height && film.frames_per_second() == 25.0 &&
                  film.frame_count() == orig,
              std::string(f.name) + ".ogv: " + std::to_string(film.width()) + "x" + std::to_string(film.height()) +
                  ", " + std::to_string(film.frame_count()) + " Bilder zu " + std::to_string(orig) + " im AVI");
        if (orig != f.frames) continue;  // not the German release
        for (const Reference& r : kReference)
            if (std::string(r.name) == f.name) check_reference(film, r, "Theora");
    }
}

// Our own clip, 3 pictures of 36 x 20 (the coded frame is 48 x 32): red, green, blue. Made with
// ffmpeg -f lavfi -i color=red:s=36x20:r=25:d=0.04 -f lavfi -i color=lime:s=36x20:r=25:d=0.04
// -f lavfi -i color=blue:s=36x20:r=25:d=0.04 -filter_complex concat=n=3 -pix_fmt yuv420p -c:v libtheora -q:v 10
SILVER_TEST(video_theora_clip) {
    const std::vector<uint8_t> bytes = read_file(join_path(SILVER_SOURCE_DIR, "tests/data/three_colors.ogv"));
    TheoraFilm film({bytes.data(), bytes.size()});
    check(film.width() == 36 && film.height() == 20 && film.frame_count() == 3 && film.frames_per_second() == 25.0,
          "Theora: 36x20, 3 Bilder, 25/s");
    // Channel that is on in every corner of the picture, the two others off (video range, rounding up to 3).
    auto is = [&](size_t i, int channel) {
        const std::vector<uint32_t>& px = film.frame(i);
        bool ok = px.size() == 36 * 20;
        for (const size_t at : {size_t(0), size_t(35), size_t(36 * 19), size_t(36 * 20 - 1)}) {
            const int c[3] = {px_r(px[at]), px_g(px[at]), px_b(px[at])};
            for (int k = 0; k < 3; ++k) ok = ok && (k == channel ? c[k] >= 252 : c[k] <= 3);
        }
        return ok;
    };
    check(is(0, 0) && is(1, 1) && is(2, 2), "Theora: rot, grün, blau");
    check(is(99, 2), "Theora: hinter dem Ende das letzte Bild");
    check(is(0, 0) && is(1, 1), "Theora: zurück an den Anfang und wieder vor");

    auto throws = [](const std::vector<uint8_t>& v) {
        try {
            const TheoraFilm broken({v.data(), v.size()});
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    check(throws(std::vector<uint8_t>(100, 0x55)), "Theora: keine Ogg-Datei abgelehnt");
    check(throws(std::vector<uint8_t>(bytes.begin(), bytes.begin() + 100)),
          "Theora: abgeschnittene Kopfdaten abgelehnt");
}

SILVER_TEST(video_audio_bridge) {
    re::Mixer m(mixer_config());
    {
        VideoAudio silent(m, 0.0);
        check(silent.clock(0.25) == 0.25 && silent.clock(0.5) == 0.5 && !silent.has_audio(),
              "Brücke: ohne Ton läuft die Uhr mit der Wanduhr");
    }
    VideoAudio va(m, 0.0);
    // 1000 Abtastpunkte Stereo, links i, rechts -i
    std::vector<int16_t> pcm(4000);
    for (int i = 0; i < 2000; ++i) pcm[size_t(i) * 2] = int16_t(i), pcm[size_t(i) * 2 + 1] = int16_t(-i);
    PcmBlock b;
    b.track = 1, b.sample_rate = 44100, b.channels = 2, b.samples = pcm.data(), b.frames = 1000;
    va.push(b);
    check(m.voice_count() == 1 && va.handle() != 0, "Brücke: erster Block startet eine Stimme");
    std::vector<int16_t> out(2400);
    m.render(out.data(), 600);
    bool exact = true;
    for (int i = 0; i < 600; ++i) exact = exact && out[size_t(i) * 2] == i && out[size_t(i) * 2 + 1] == -i;
    check(exact, "Brücke: gleiche Rate, Werte unverändert im Mischer (Kategorie Film, Lautstärke 1)");
    check(std::fabs(va.clock(5.0) - 600.0 / 44100) < 1e-9, "Brücke: Uhr = gemischte Abtastpunkte / Rate");
    // Quelle läuft leer: Rest still, Uhr bleibt stehen, Aussetzer gezählt
    m.render(out.data(), 600);
    bool tail = true;
    for (int i = 0; i < 399; ++i) tail = tail && out[size_t(i) * 2] == 600 + i;
    for (int i = 399; i < 600; ++i) tail = tail && out[size_t(i) * 2] == 0 && out[size_t(i) * 2 + 1] == 0;
    check(tail && va.underruns() == 1, "Brücke: leere Quelle gibt Stille und zählt einen Aussetzer");
    const double stalled = va.clock(6.0);
    check(std::fabs(stalled - 999.0 / 44100) < 1e-9, "Brücke: Uhr steht bei leerer Quelle");
    // Nachschub setzt nahtlos fort; andere Spur wird verworfen
    PcmBlock other = b;
    other.track = 2;
    va.push(other);
    b.samples = pcm.data() + 2000;
    va.push(b);
    check(va.dropped_blocks() == 1, "Brücke: Block einer anderen Spur verworfen");
    m.render(out.data(), 1001);
    // Der letzte Wert (1999) wartet auf seinen Nachbarn für die Zwischenrechnung, bis finish() kommt.
    check(out[0] == 999 && out[2] == 1000 && out[1998] == 1998 && out[2000] == 0,
          "Brücke: Nachschub setzt nahtlos fort");
    // Ende: Stimme verschwindet, Uhr läuft mit der Wanduhr ab der letzten Tonlage weiter
    va.finish();
    m.render(out.data(), 10);
    const double at_end = va.clock(7.0);
    check(m.voice_count() == 0 && std::fabs(at_end - 2000.0 / 44100) < 1e-9,
          "Brücke: nach finish() endet die Stimme mit dem letzten Wert");
    check(std::fabs(va.clock(8.0) - (at_end + 1.0)) < 1e-9, "Brücke: danach läuft die Uhr frei weiter");
    check(va.clock(0.0) >= va.clock(-1.0) && va.clock(0.0) >= at_end, "Brücke: Uhr steigt nie ab");

    // Umrechnung 22050 Hz mono: doppelt so lang, Kategorie Film mit eigener Lautstärke; Vorlauf zieht ab.
    re::Mixer m2(mixer_config());
    m2.set_category_volume(SoundCategory::Film, 0.5f);
    VideoAudio v2(m2, 0.05);
    std::vector<int16_t> mono(2205, 1000);
    PcmBlock c;
    c.sample_rate = 22050, c.channels = 1, c.samples = mono.data(), c.frames = mono.size();
    v2.push(c);
    v2.finish();
    std::vector<int16_t> o2(44100 * 2);
    m2.render(o2.data(), 44100);
    size_t nonzero = 0;
    bool half = true;
    for (size_t i = 0; i < 44100; ++i)
        if (o2[i * 2]) ++nonzero, half = half && o2[i * 2] == 500 && o2[i * 2 + 1] == 500;
    check(nonzero >= 4408 && nonzero <= 4410 && half && m2.voice_count() == 0,
          "Brücke: 0,1 s mit 22050 Hz ergeben " + std::to_string(nonzero) + " Ausgabepunkte, Lautstärke Film 0,5");
    re::Mixer m3(mixer_config());
    VideoAudio v3(m3, 0.05);
    v3.push(c);
    m3.render(o2.data(), 4410);  // 2205 Eingabepunkte = 0,1 s
    check(std::fabs(v3.clock(0.0) - 0.05) < 0.001, "Brücke: Uhr = gespielt minus Vorlauf (0,1 s - 0,05 s)");
}

// Hilfsfall für den einmaligen Abgleich mit ffmpeg (nicht Teil der Prüfung): schreibt Bilder einer gewandelten
// AVI als rohes RGB24 hintereinander. SILVER_MJPEG_DUMP=<datei.avi>, SILVER_MJPEG_DUMP_FRAMES=0,75,...,
// SILVER_MJPEG_DUMP_OUT=<ausgabe>.
SILVER_TEST(video_convert_dump) {
    const char* in = std::getenv("SILVER_MJPEG_DUMP");
    const char* frames = std::getenv("SILVER_MJPEG_DUMP_FRAMES");
    const char* out = std::getenv("SILVER_MJPEG_DUMP_OUT");
    if (!in || !frames || !out) return;
    MappedFile file(in);
    MjpegAvi m(file.view());
    std::vector<uint8_t> rgb;
    std::string list = frames;
    size_t pos = 0, n = 0;
    while (pos < list.size()) {
        const size_t comma = list.find(',', pos);
        const size_t idx = size_t(std::strtoul(list.substr(pos, comma - pos).c_str(), nullptr, 10));
        for (uint32_t p : m.frame(idx)) rgb.push_back(px_r(p)), rgb.push_back(px_g(p)), rgb.push_back(px_b(p));
        ++n;
        pos = comma == std::string::npos ? list.size() : comma + 1;
    }
    write_file(out, rgb);
    check(true, std::to_string(n) + " Bilder nach " + out);
}
