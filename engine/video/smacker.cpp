#include "video/smacker.h"

#include <cstring>
#include <stdexcept>
#include <string>

namespace silver {
namespace {

// Bitstrom wie im MultimediaWiki beschrieben: Bytes nacheinander, in jedem Byte das niedrigste Bit zuerst.
// Mehrbitwerte setzen sich ebenso vom niedrigsten Bit an zusammen.
class BitReader {
public:
    explicit BitReader(ByteView v) : data_(v.data), bits_(v.size * 8) {}
    uint32_t bit() {
        if (pos_ >= bits_) throw std::runtime_error("Smacker: Bitstrom zu kurz");
        uint32_t b = (data_[pos_ >> 3] >> (pos_ & 7)) & 1u;
        ++pos_;
        return b;
    }
    uint32_t bits(int n) {
        uint32_t v = 0;
        for (int i = 0; i < n; ++i) v |= bit() << i;
        return v;
    }
    size_t remaining() const { return bits_ - pos_; }

private:
    const uint8_t* data_;
    size_t bits_;
    size_t pos_ = 0;
};

constexpr int kMaxDepth = 32;  // Codes länger als 32 Bit kommen laut Wiki nicht vor; schützt vor Endlosrekursion

struct Node {
    int32_t zero = -1;
    int32_t one = -1;
    int32_t leaf = -1;  // >= 0: Blatt, Index in die Werte
};

// Kleiner Baum mit 8-Bit-Blättern. Aufbau rekursiv: Bit 1 = Verzweigung (erst Zweig 0, dann Zweig 1),
// Bit 0 = Blatt mit 8 Bit Wert. Fehlt der Baum, liefert er 0 ohne Bits zu lesen.
struct ByteTree {
    std::vector<Node> nodes;
    std::vector<uint8_t> values;

    int32_t read(BitReader& br, int depth) {
        int32_t idx = int32_t(nodes.size());
        nodes.push_back({});
        if (br.bit()) {
            if (depth >= kMaxDepth) throw std::runtime_error("Smacker: Huffman-Baum zu tief");
            int32_t z = read(br, depth + 1);
            int32_t o = read(br, depth + 1);
            nodes[idx].zero = z;
            nodes[idx].one = o;
        } else {
            nodes[idx].leaf = int32_t(values.size());
            values.push_back(uint8_t(br.bits(8)));
        }
        return idx;
    }
    uint8_t get(BitReader& br) const {
        if (nodes.empty()) return 0;
        int32_t n = 0;
        while (nodes[n].leaf < 0) n = br.bit() ? nodes[n].one : nodes[n].zero;
        return values[nodes[n].leaf];
    }
};

// Kopfbaum mit Präsenzbit und abschließendem Nullbit.
void read_byte_tree(BitReader& br, ByteTree& t) {
    if (!br.bit()) return;
    t.read(br, 0);
    if (br.bit() != 0) throw std::runtime_error("Smacker: Endbit hinter kleinem Baum ist nicht 0");
}

constexpr uint32_t kMaxSoundBlock = 4u << 20;  // bytes of one frame, over 10 s of 16 bit stereo at 96 kHz

const char* kTreeNames[4] = {"MMap", "MClr", "Full", "Type"};

// Lauflängen der Blockketten: Index 0 bis 58 heißt 1 bis 59 Blöcke, 59 bis 63 heißen 128, 256, 512, 1024, 2048.
int block_run(uint32_t index) {
    static const int kLong[5] = {128, 256, 512, 1024, 2048};
    return index < 59 ? int(index) + 1 : kLong[index - 59];
}

// 6-Bit-Farbwerte auf 8 Bit: (v << 2) | (v >> 4). Ergibt dieselben Werte wie die Tabelle im Wiki
// (0x00, 0x04, ..., 0x41, ..., 0xff).
uint8_t expand6(uint8_t v) {
    v &= 0x3f;
    return uint8_t((v << 2) | (v >> 4));
}

}  // namespace

// Großer Baum mit 16-Bit-Blättern. Kopf: Präsenzbit, Baum der unteren Bytes, Baum der oberen Bytes, drei
// 16-Bit-Escape-Werte, Baumstruktur (Blatt = unteres Byte aus dem ersten, oberes aus dem zweiten kleinen Baum),
// Nullbit. Ein Blatt, dessen Wert einem Escape-Wert gleicht, wird zum Platzhalter für einen der drei zuletzt
// gelieferten Werte; er beginnt in jedem Bild bei 0 (Wiki: "recently used values", FFmpeg setzt die Plätze je
// Bild zurück).
struct SmackerDecoder::Tree {
    std::vector<Node> nodes;
    std::vector<uint16_t> values;
    int32_t last[3] = {-1, -1, -1};
    uint32_t escapes[3] = {};

    int32_t read(BitReader& br, const ByteTree& lo, const ByteTree& hi, int depth) {
        int32_t idx = int32_t(nodes.size());
        nodes.push_back({});
        if (br.bit()) {
            if (depth >= kMaxDepth) throw std::runtime_error("Smacker: Huffman-Baum zu tief");
            int32_t z = read(br, lo, hi, depth + 1);
            int32_t o = read(br, lo, hi, depth + 1);
            nodes[idx].zero = z;
            nodes[idx].one = o;
        } else {
            // Erst das untere, dann das obere Byte (zwei Anweisungen: die Auswertungsreihenfolge der Operanden
            // von | ist in C++ nicht festgelegt).
            uint32_t v = lo.get(br);
            v |= uint32_t(hi.get(br)) << 8;
            int32_t slot = int32_t(values.size());
            for (int i = 0; i < 3; ++i) {
                if (v == escapes[i]) {
                    last[i] = slot;
                    v = 0;
                    break;
                }
            }
            nodes[idx].leaf = slot;
            values.push_back(uint16_t(v));
        }
        return idx;
    }

    void read_header(BitReader& br) {
        if (!br.bit()) {
            // Fehlender Baum: ein Blatt mit 0, alle Platzhalter auf einen eigenen Platz.
            nodes.assign(1, Node{});
            nodes[0].leaf = 0;
            values.assign(2, 0);
            last[0] = last[1] = last[2] = 1;
            return;
        }
        ByteTree lo, hi;
        read_byte_tree(br, lo);
        read_byte_tree(br, hi);
        for (int i = 0; i < 3; ++i) escapes[i] = br.bits(16);
        read(br, lo, hi, 0);
        if (br.bit() != 0) throw std::runtime_error("Smacker: Endbit hinter großem Baum ist nicht 0");
        for (int i = 0; i < 3; ++i) {
            if (last[i] < 0) {
                last[i] = int32_t(values.size());
                values.push_back(0);
            }
        }
    }

    void reset() {
        for (int i = 0; i < 3; ++i) values[last[i]] = 0;
    }

    uint16_t get(BitReader& br) {
        int32_t n = 0;
        while (nodes[n].leaf < 0) n = br.bit() ? nodes[n].one : nodes[n].zero;
        uint16_t v = values[nodes[n].leaf];
        if (values[last[0]] != v) {
            values[last[2]] = values[last[1]];
            values[last[1]] = values[last[0]];
            values[last[0]] = v;
        }
        return v;
    }
};

double SmackerHeader::frame_ms() const {
    if (frame_rate > 0) return double(frame_rate);
    if (frame_rate < 0) return -double(frame_rate) / 100.0;
    return 100.0;
}

SmackerHeader parse_smacker_header(ByteView file) {
    ByteReader r(file);
    std::string sig = r.chars(4);
    SmackerHeader h;
    if (sig == "SMK2")
        h.version = 2;
    else if (sig == "SMK4")
        h.version = 4;
    else
        throw std::runtime_error("Smacker: Kennung fehlt");
    h.width = r.u32();
    h.height = r.u32();
    h.frames = r.u32();
    h.frame_rate = r.i32();
    h.flags = r.u32();
    for (uint32_t& v : h.audio_size) v = r.u32();
    h.trees_size = r.u32();
    for (uint32_t& v : h.table_size) v = r.u32();
    for (uint32_t& v : h.audio_rate) v = r.u32();
    r.u32();  // frei
    if (h.width == 0 || h.height == 0 || h.width > 4096 || h.height > 4096)
        throw std::runtime_error("Smacker: unplausible Bildgröße");
    if (h.frames == 0 || h.frames > 100000) throw std::runtime_error("Smacker: unplausible Bildzahl");
    return h;
}

SmackerDecoder::SmackerDecoder(ByteView file) : file_(file) {
    header_ = parse_smacker_header(file);
    if (header_.width % 4 || header_.height % 4) throw std::runtime_error("Smacker: Bildmaße nicht durch 4 teilbar");
    for (int i = 0; i < 7; ++i) {
        uint32_t r = header_.audio_rate[i];
        SmackerAudioTrack& t = audio_[i];
        t.present = (r & 0x40000000u) != 0;
        t.compressed = (r & 0x80000000u) != 0;
        t.is16 = (r & 0x20000000u) != 0;
        t.stereo = (r & 0x10000000u) != 0;
        t.rate = r & 0x00ffffffu;
    }

    const size_t count = header_.frames + (header_.has_ring_frame() ? 1 : 0);
    ByteReader r(file, kSmackerHeaderSize);
    frame_sizes_.resize(count);
    frame_types_.resize(count);
    for (size_t i = 0; i < count; ++i) frame_sizes_[i] = r.u32();
    for (size_t i = 0; i < count; ++i) frame_types_[i] = r.u8();

    try {
        BitReader br(file.sub(r.pos(), header_.trees_size));
        for (int i = 0; i < 4; ++i) {
            trees_[i] = new Tree();
            try {
                trees_[i]->read_header(br);
            } catch (const std::exception& e) {
                throw std::runtime_error(std::string(e.what()) + " (Baum " + kTreeNames[i] + ")");
            }
        }
        r.skip(header_.trees_size);

        frame_offsets_.resize(count);
        size_t pos = r.pos();
        for (size_t i = 0; i < count; ++i) {
            frame_offsets_[i] = uint32_t(pos);
            pos += frame_sizes_[i] & ~3u;  // untere 2 Bit: Flags (Wiki: Bit 0 Schlüsselbild)
            if (pos > file.size) throw std::runtime_error("Smacker: Bild " + std::to_string(i) + " hinter Dateiende");
        }
    } catch (...) {
        for (Tree*& t : trees_) delete t, t = nullptr;
        throw;
    }

    image_.width = int(header_.width);
    image_.height = int(header_.height);
    image_.pixels.assign(size_t(header_.width) * header_.height, 0);
    if (header_.flags & 4) {
        doubled_.width = image_.width;
        doubled_.height = image_.height * 2;
        doubled_.pixels.assign(image_.pixels.size() * 2, 0);
    }
}

SmackerDecoder::~SmackerDecoder() {
    for (Tree* t : trees_) delete t;
}

void SmackerDecoder::rewind() {
    current_ = -1;
    on_ring_ = false;
}

bool SmackerDecoder::next_frame(bool loop) {
    int next = current_ + 1;
    if (next >= frame_count()) {
        if (!loop) return false;
        if (header_.has_ring_frame()) {
            // Ringbild: Differenz vom letzten zum ersten Bild, danach geht es mit Bild 1 weiter.
            decode_frame(header_.frames);
            current_ = 0;
            on_ring_ = true;
            return true;
        }
        next = 0;
    }
    decode_frame(size_t(next));
    current_ = next;
    on_ring_ = false;
    return true;
}

void SmackerDecoder::decode_frame(size_t index) {
    ByteView frame = file_.sub(frame_offsets_[index], frame_sizes_[index] & ~3u);
    const uint8_t type = frame_types_[index];
    size_t pos = 0;
    if (type & 1) {
        if (frame.size < 1) throw std::runtime_error("Smacker: Palettenblock fehlt");
        size_t len = size_t(frame[0]) * 4;  // Länge in 4-Byte-Einheiten, einschließlich dieses Bytes
        if (len == 0) throw std::runtime_error("Smacker: Palettenblock mit Länge 0");
        decode_palette(frame.sub(1, len - 1));
        pos += len;
    }
    for (int t = 0; t < 7; ++t) {
        if (!(type & (2 << t))) continue;
        uint32_t len = frame.read<uint32_t>(pos);  // Länge einschließlich dieser 4 Byte
        if (len < 4) throw std::runtime_error("Smacker: Tonblock zu kurz");
        if (audio_cb_) decode_audio(t, frame.sub(pos + 4, len - 4), index);
        pos += len;
    }
    decode_video(frame.from(pos));
}

// Palettenänderung (Wiki): Byte b mit Bit 7: (b & 0x7f) + 1 Einträge bleiben; mit Bit 6: (b & 0x3f) + 1 Einträge
// aus der vorigen Palette ab dem Index im nächsten Byte kopieren; sonst ist b der Rotwert, es folgen Grün und Blau
// (je 6 Bit). Kopiert wird aus der Palette vor dieser Änderung.
void SmackerDecoder::decode_palette(ByteView chunk) {
    const Palette old = palette_;
    ByteReader r(chunk);
    int entry = 0;
    while (entry < 256) {
        uint8_t b = r.u8();
        if (b & 0x80) {
            entry += (b & 0x7f) + 1;
        } else if (b & 0x40) {
            int count = (b & 0x3f) + 1;
            int from = r.u8();
            if (from + count > 256) throw std::runtime_error("Smacker: Palettenkopie über Index 255");
            for (int i = 0; i < count && entry < 256; ++i, ++entry)
                std::memcpy(palette_.rgb + entry * 3, old.rgb + (from + i) * 3, 3);
        } else {
            palette_.rgb[entry * 3 + 0] = expand6(b);
            palette_.rgb[entry * 3 + 1] = expand6(r.u8());
            palette_.rgb[entry * 3 + 2] = expand6(r.u8());
            ++entry;
        }
    }
}

// Ton (Wiki "Smacker", Abschnitt Audio; Reihenfolge der Startwerte nach FFmpeg gelesen). Keine der 362 Dateien
// hat Ton, dieser Teil ist deshalb nicht an echten Daten geprüft. Gepackt: u32 Bytezahl entpackt, dann Bitstrom:
// Bit "Daten vorhanden", Bit Stereo, Bit 16 Bit, je Kanal (und je Byte bei 16 Bit) ein kleiner Baum, Startwerte
// (zuerst rechts, 16 Bit mit vertauschten Bytes), dann Differenzen. Ungepackt: PCM roh.
void SmackerDecoder::decode_audio(int track, ByteView chunk, size_t frame_index) {
    const SmackerAudioTrack& t = audio_[track];
    if (header_.audio_rate[track] & 0x0c000000u) throw std::runtime_error("Smacker: Bink-Ton nicht unterstützt");
    std::vector<int16_t> out;
    int channels = t.stereo ? 2 : 1;
    if (!t.compressed) {
        if (t.is16) {
            out.resize(chunk.size / 2);
            for (size_t i = 0; i < out.size(); ++i) out[i] = chunk.read<int16_t>(i * 2);
        } else {
            out.resize(chunk.size);
            for (size_t i = 0; i < out.size(); ++i) out[i] = int16_t((int(chunk[i]) - 128) * 256);
        }
    } else {
        uint32_t unpacked = chunk.read<uint32_t>(0);
        BitReader br(chunk.from(4));
        if (!br.bit()) return;  // keine Daten in diesem Bild
        bool stereo = br.bit() != 0;
        bool is16 = br.bit() != 0;
        if (stereo != t.stereo || is16 != t.is16) throw std::runtime_error("Smacker: Tonblock passt nicht zum Kopf");
        ByteTree trees[4];
        const int tree_count = (stereo ? 2 : 1) * (is16 ? 2 : 1);
        for (int i = 0; i < tree_count; ++i) read_byte_tree(br, trees[i]);
        int pred[2] = {0, 0};
        const size_t total = is16 ? unpacked / 2 : unpacked;
        // A value takes no bits under a tree with a single leaf, so the stream itself sets no limit.
        if (unpacked > kMaxSoundBlock) throw std::runtime_error("Smacker: Tonblock unplausibel groß");
        out.reserve(total);
        if (is16) {
            for (int c = stereo ? 1 : 0; c >= 0; --c) {
                uint32_t v = br.bits(16);
                pred[c] = int16_t(((v & 0xff) << 8) | (v >> 8));
            }
            for (int c = 0; c < channels; ++c) out.push_back(int16_t(pred[c]));
            for (size_t i = out.size(); i < total; ++i) {
                int c = stereo ? int(i & 1) : 0;
                uint32_t lo = trees[c * 2].get(br);
                uint32_t hi = trees[c * 2 + 1].get(br);
                pred[c] = int16_t(pred[c] + int16_t(lo | (hi << 8)));
                out.push_back(int16_t(pred[c]));
            }
        } else {
            for (int c = stereo ? 1 : 0; c >= 0; --c) pred[c] = int(br.bits(8));
            for (int c = 0; c < channels; ++c) out.push_back(int16_t((pred[c] - 128) * 256));
            for (size_t i = out.size(); i < total; ++i) {
                int c = stereo ? int(i & 1) : 0;
                pred[c] = (pred[c] + int8_t(trees[c].get(br))) & 0xff;
                out.push_back(int16_t((pred[c] - 128) * 256));
            }
        }
    }
    PcmBlock block;
    block.track = track;
    block.sample_rate = t.rate;
    block.channels = channels;
    block.samples = out.data();
    block.frames = out.size() / size_t(channels);
    block.start_seconds = double(frame_index) * header_.frame_ms() / 1000.0;
    audio_cb_(block);
}

// Videobitstrom (Wiki): Blöcke zu 4x4 Pixeln zeilenweise. Type-Baum liefert je Kette: Bit 0-1 Art, Bit 2-7
// Lauflänge, Bit 8-15 Füllfarbe. Arten: 0 Mono (MClr: zwei Farben, MMap: 16 Bit Maske, je Zeile 4 Bit, Bit
// gesetzt = obere Farbe), 1 Voll (je Zeile zwei Werte aus Full: erst Pixel 2/3, dann 0/1), 2 Leer (Block bleibt
// aus dem vorigen Bild), 3 Füllung.
void SmackerDecoder::decode_video(ByteView data) {
    for (Tree* t : trees_) t->reset();
    BitReader br(data);
    const int bw = int(header_.width / 4);
    const int blocks = bw * int(header_.height / 4);
    const int stride = int(header_.width);
    uint8_t* pix = image_.pixels.data();
    int blk = 0;
    while (blk < blocks) {
        uint32_t type = trees_[3]->get(br);
        int run = block_run((type >> 2) & 0x3f);
        int kind = int(type & 3);
        if (header_.version == 4 && kind == 1) throw std::runtime_error("Smacker: SMK4-Vollblöcke nicht unterstützt");
        for (; run > 0 && blk < blocks; --run, ++blk) {
            uint8_t* out = pix + size_t(blk / bw) * 4 * stride + size_t(blk % bw) * 4;
            switch (kind) {
                case 0: {
                    uint32_t colors = trees_[1]->get(br);
                    uint32_t map = trees_[0]->get(br);
                    uint8_t hi = uint8_t(colors >> 8), lo = uint8_t(colors);
                    for (int y = 0; y < 4; ++y, out += stride, map >>= 4)
                        for (int x = 0; x < 4; ++x) out[x] = (map >> x) & 1 ? hi : lo;
                    break;
                }
                case 1:
                    for (int y = 0; y < 4; ++y, out += stride) {
                        uint32_t p = trees_[2]->get(br);
                        out[2] = uint8_t(p);
                        out[3] = uint8_t(p >> 8);
                        p = trees_[2]->get(br);
                        out[0] = uint8_t(p);
                        out[1] = uint8_t(p >> 8);
                    }
                    break;
                case 2:
                    break;
                default: {
                    uint8_t c = uint8_t(type >> 8);
                    for (int y = 0; y < 4; ++y, out += stride) std::memset(out, c, 4);
                    break;
                }
            }
            ++block_stats_[kind];
        }
    }
    unused_bits_ = br.remaining();
    if (header_.flags & 4) {
        // Y-verdoppelt: jede Zeile zweimal zeigen.
        for (int y = 0; y < int(header_.height); ++y)
            for (int k = 0; k < 2; ++k)
                std::memcpy(&doubled_.pixels[size_t(2 * y + k) * stride], pix + size_t(y) * stride, size_t(stride));
    }
}

}  // namespace silver
