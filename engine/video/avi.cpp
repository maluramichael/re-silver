#include "video/avi.h"

#include <algorithm>
#include <climits>
#include <stdexcept>

namespace silver {
namespace {

std::string fourcc(ByteView v, size_t at) {
    std::string s;
    for (size_t i = 0; i < 4; ++i) s += char(v[at + i]);
    return s;
}

void parse_strh(ByteView d, AviStream& s) {
    if (d.size < 48) throw std::runtime_error("AVI: strh zu kurz");
    s.type = fourcc(d, 0);
    s.handler = fourcc(d, 4);
    // fccType, fccHandler, dwFlags, wPriority, wLanguage, dwInitialFrames, dwScale, dwRate, dwStart, dwLength,
    // dwSuggestedBufferSize, dwQuality, dwSampleSize, rcFrame
    s.scale = d.read<uint32_t>(20);
    s.rate = d.read<uint32_t>(24);
    s.start = d.read<uint32_t>(28);
    s.length = d.read<uint32_t>(32);
    s.suggested_buffer = d.read<uint32_t>(36);
    s.quality = d.read<uint32_t>(40);
    s.sample_size = d.read<uint32_t>(44);
}

void parse_strf(ByteView d, AviStream& s) {
    s.format.assign(d.begin(), d.end());
    if (s.type == "vids") {
        // BITMAPINFOHEADER: biSize, biWidth, biHeight, biPlanes, biBitCount, biCompression, ...
        if (d.size < 40) throw std::runtime_error("AVI: BITMAPINFOHEADER zu kurz");
        s.bmp_width = d.read<int32_t>(4);
        s.bmp_height = d.read<int32_t>(8);
        s.bmp_bit_count = d.read<uint16_t>(14);
        s.bmp_compression = fourcc(d, 16);
    } else if (s.type == "auds") {
        // WAVEFORMATEX: wFormatTag, nChannels, nSamplesPerSec, nAvgBytesPerSec, nBlockAlign, wBitsPerSample,
        // cbSize; bei IMA ADPCM folgt wSamplesPerBlock.
        if (d.size < 16) throw std::runtime_error("AVI: WAVEFORMATEX zu kurz");
        s.wave_format = d.read<uint16_t>(0);
        s.channels = d.read<uint16_t>(2);
        s.sample_rate = d.read<uint32_t>(4);
        s.avg_bytes_per_sec = d.read<uint32_t>(8);
        s.block_align = d.read<uint16_t>(12);
        s.bits_per_sample = d.read<uint16_t>(14);
        if (d.size >= 20 && d.read<uint16_t>(16) >= 2) s.samples_per_block = d.read<uint16_t>(18);
    }
}

// Datenblock "NNxx" einem Strom zuordnen: die ersten zwei Zeichen sind die Stromnummer als Dezimalziffern.
int stream_of(const std::string& id) {
    if (id.size() != 4 || id[0] < '0' || id[0] > '9' || id[1] < '0' || id[1] > '9') return -1;
    return (id[0] - '0') * 10 + (id[1] - '0');
}

void walk_movi(ByteView file, size_t pos, size_t end, AviFile& avi) {
    while (pos + 8 <= end) {
        std::string id = fourcc(file, pos);
        uint32_t size = file.read<uint32_t>(pos + 4);
        if (size > end - pos - 8) throw std::runtime_error("AVI: Block '" + id + "' über das Listenende");
        if (id == "LIST") {
            walk_movi(file, pos + 12, pos + 8 + size, avi);  // 'rec ' fasst Blöcke zusammen
        } else {
            int s = stream_of(id);
            if (s >= 0 && size_t(s) < avi.streams.size())
                avi.streams[size_t(s)].chunks.push_back({uint32_t(pos + 8), size});
        }
        pos += 8 + size + (size & 1);  // RIFF: Blöcke auf gerade Länge aufgefüllt
    }
}

// IMA-Tabellen (IMA "Recommended Practices for Enhancing Digital Audio Compatibility in Multimedia Systems", 1992).
const int16_t kImaStep[89] = {7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,   21,    23,
                              25,    28,    31,    34,    37,    41,    45,    50,    55,    60,    66,   73,    80,
                              88,    97,    107,   118,   130,   143,   157,   173,   190,   209,   230,  253,   279,
                              307,   337,   371,   408,   449,   494,   544,   598,   658,   724,   796,  876,   963,
                              1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,  2272,  2499,  2749, 3024,  3327,
                              3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,  9493, 10442, 11487,
                              12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
const int8_t kImaIndex[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

struct ImaChannel {
    int pred = 0;
    int index = 0;
    int16_t step(int nibble) {
        int s = kImaStep[index];
        int diff = s >> 3;
        if (nibble & 4) diff += s;
        if (nibble & 2) diff += s >> 1;
        if (nibble & 1) diff += s >> 2;
        pred += (nibble & 8) ? -diff : diff;
        pred = std::max(-32768, std::min(32767, pred));
        index = std::max(0, std::min(88, index + kImaIndex[nibble & 7]));
        return int16_t(pred);
    }
};

constexpr int kMsAdapt[16] = {230, 230, 230, 230, 307, 409, 512, 614, 768, 614, 512, 409, 307, 230, 230, 230};
constexpr int kMsMaxDelta = INT_MAX / 768;  // 768 is the biggest factor; only broken sound gets that far
constexpr int kMsCoef1[7] = {256, 512, 0, 192, 240, 460, 392};
constexpr int kMsCoef2[7] = {0, -256, 0, 64, 0, -208, -232};

struct MsChannel {
    int coef1 = 0, coef2 = 0, delta = 0, s1 = 0, s2 = 0;
    int16_t step(int nibble) {
        int v = (s1 * coef1 + s2 * coef2) / 256 + (nibble < 8 ? nibble : nibble - 16) * delta;
        v = std::max(-32768, std::min(32767, v));
        s2 = s1;
        s1 = v;
        delta = std::clamp(kMsAdapt[nibble] * delta / 256, 16, kMsMaxDelta);
        return int16_t(v);
    }
};

}  // namespace

AviFile parse_avi(ByteView file) {
    if (file.size < 12 || fourcc(file, 0) != "RIFF" || fourcc(file, 8) != "AVI ")
        throw std::runtime_error("AVI: keine RIFF-AVI-Datei");
    const size_t riff_end = std::min(file.size, size_t(file.read<uint32_t>(4)) + 8);
    AviFile avi;
    bool have_avih = false, have_movi = false;
    size_t pos = 12;
    while (pos + 8 <= riff_end) {
        std::string id = fourcc(file, pos);
        uint32_t size = file.read<uint32_t>(pos + 4);
        if (size > riff_end - pos - 8) throw std::runtime_error("AVI: Block '" + id + "' über das Dateiende");
        ByteView body = file.sub(pos + 8, size);
        if (id == "LIST" && fourcc(body, 0) == "hdrl") {
            size_t p = 4;
            while (p + 8 <= body.size) {
                std::string sid = fourcc(body, p);
                uint32_t ssize = body.read<uint32_t>(p + 4);
                ByteView sub = body.sub(p + 8, ssize);
                if (sid == "avih") {
                    ByteReader r(sub);
                    AviMainHeader& h = avi.header;
                    h.micro_sec_per_frame = r.u32();
                    h.max_bytes_per_sec = r.u32();
                    h.padding_granularity = r.u32();
                    h.flags = r.u32();
                    h.total_frames = r.u32();
                    h.initial_frames = r.u32();
                    h.streams = r.u32();
                    h.suggested_buffer = r.u32();
                    h.width = r.u32();
                    h.height = r.u32();
                    have_avih = true;
                } else if (sid == "LIST" && fourcc(sub, 0) == "strl") {
                    AviStream s;
                    size_t q = 4;
                    while (q + 8 <= sub.size) {
                        std::string tid = fourcc(sub, q);
                        uint32_t tsize = sub.read<uint32_t>(q + 4);
                        ByteView t = sub.sub(q + 8, tsize);
                        if (tid == "strh")
                            parse_strh(t, s);
                        else if (tid == "strf")
                            parse_strf(t, s);
                        q += 8 + tsize + (tsize & 1);
                    }
                    avi.streams.push_back(std::move(s));
                }
                p += 8 + ssize + (ssize & 1);
            }
        } else if (id == "LIST" && fourcc(body, 0) == "movi") {
            walk_movi(file, pos + 12, pos + 8 + size, avi);
            have_movi = true;
        } else if (id == "idx1") {
            avi.index_entries = size / 16;
        }
        pos += 8 + size + (size & 1);
    }
    // OpenDML: Dateien über 1 GB setzen 'movi' in weiteren RIFF-Blöcken 'AVIX' fort (OpenDML AVI File Format
    // Extensions 1.02, Matrox 1996). Die Originale und die gewandelten Filme bleiben darunter; gelesen wird es
    // trotzdem, damit eine Wandlung mit höherer Qualität nicht still abgeschnitten wird.
    size_t next = riff_end + (riff_end & 1);
    while (next + 12 <= file.size && fourcc(file, next) == "RIFF" && fourcc(file, next + 8) == "AVIX") {
        const size_t end = std::min(file.size, next + 8 + size_t(file.read<uint32_t>(next + 4)));
        size_t p = next + 12;
        while (p + 8 <= end) {
            const uint32_t size = file.read<uint32_t>(p + 4);
            if (size > end - p - 8) throw std::runtime_error("AVI: AVIX-Block über das Dateiende");
            if (fourcc(file, p) == "LIST" && fourcc(file, p + 8) == "movi") walk_movi(file, p + 12, p + 8 + size, avi);
            p += 8 + size + (size & 1);
        }
        next = end + (end & 1);
    }
    if (!have_avih) throw std::runtime_error("AVI: avih fehlt");
    if (!have_movi) throw std::runtime_error("AVI: movi fehlt");
    if (avi.streams.size() != avi.header.streams) throw std::runtime_error("AVI: Stromzahl passt nicht zu avih");
    return avi;
}

size_t decode_ima_adpcm_block(ByteView block, int channels, std::vector<int16_t>& out) {
    if (channels < 1 || channels > 2) throw std::runtime_error("IMA ADPCM: nur Mono und Stereo");
    const size_t head = 4 * size_t(channels);
    if (block.size < head) throw std::runtime_error("IMA ADPCM: Block kürzer als sein Kopf");
    ImaChannel ch[2];
    for (int c = 0; c < channels; ++c) {
        ch[c].pred = block.read<int16_t>(4 * c);
        ch[c].index = block[4 * c + 2];
        if (ch[c].index > 88) throw std::runtime_error("IMA ADPCM: Schrittindex über 88");
        out.push_back(int16_t(ch[c].pred));
    }
    // Danach Gruppen zu 4 Byte je Kanal (8 Werte), Kanäle abwechselnd.
    const size_t groups = (block.size - head) / (4 * size_t(channels));
    const size_t base = out.size();
    out.resize(base + groups * 8 * size_t(channels));
    for (size_t g = 0; g < groups; ++g) {
        for (int c = 0; c < channels; ++c) {
            const uint8_t* p = block.data + head + (g * size_t(channels) + size_t(c)) * 4;
            for (int i = 0; i < 4; ++i) {
                size_t k = g * 8 + size_t(i) * 2;  // Wert k dieses Kanals in dieser Gruppe
                out[base + k * channels + c] = ch[c].step(p[i] & 0x0f);
                out[base + (k + 1) * channels + c] = ch[c].step(p[i] >> 4);
            }
        }
    }
    return 1 + groups * 8;
}

size_t decode_ms_adpcm_block(ByteView block, int channels, std::vector<int16_t>& out) {
    if (channels < 1 || channels > 2) throw std::runtime_error("MS ADPCM: nur Mono und Stereo");
    const size_t n = size_t(channels), head = 7 * n;
    if (block.size < head) throw std::runtime_error("MS ADPCM: Block kürzer als sein Kopf");
    MsChannel ch[2];
    for (size_t c = 0; c < n; ++c) {
        const uint8_t predictor = block[c];
        if (predictor > 6) throw std::runtime_error("MS ADPCM: unbekannter Koeffizientensatz");
        ch[c].coef1 = kMsCoef1[predictor];
        ch[c].coef2 = kMsCoef2[predictor];
        ch[c].delta = block.read<int16_t>(n + 2 * c);
        ch[c].s1 = block.read<int16_t>(3 * n + 2 * c);
        ch[c].s2 = block.read<int16_t>(5 * n + 2 * c);
    }
    for (size_t c = 0; c < n; ++c) out.push_back(int16_t(ch[c].s2));
    for (size_t c = 0; c < n; ++c) out.push_back(int16_t(ch[c].s1));
    // High nibble first; in stereo it is the left channel.
    size_t k = 0;
    for (size_t p = head; p < block.size; ++p) {
        for (int shift = 4; shift >= 0; shift -= 4, ++k) out.push_back(ch[k % n].step((block[p] >> shift) & 0x0f));
    }
    return 2 + k / n;
}

AviAudioDecoder::AviAudioDecoder(ByteView file, const AviStream& stream, int track)
    : file_(file), stream_(stream), track_(track) {
    if (stream.type != "auds") throw std::runtime_error("AVI: kein Tonstrom");
    if (stream.wave_format != 0x11 && stream.wave_format != 2 && stream.wave_format != 1)
        throw std::runtime_error("AVI: Tonformat " + std::to_string(stream.wave_format) + " nicht unterstützt");
    if (stream.channels < 1 || stream.channels > 2) throw std::runtime_error("AVI: nur Mono und Stereo");
    if (stream.sample_rate == 0) throw std::runtime_error("AVI: Ton ohne Abtastrate");
    if (stream.wave_format != 1 && stream.block_align == 0) throw std::runtime_error("AVI: Ton ohne Blockgröße");
}

bool AviAudioDecoder::next(const PcmCallback& cb) {
    if (chunk_ >= stream_.chunks.size()) return false;
    const AviChunk& c = stream_.chunks[chunk_++];
    ByteView data = file_.sub(c.offset, c.size);
    pcm_.clear();
    size_t frames = 0;
    if (stream_.wave_format == 1) {
        if (stream_.bits_per_sample != 16) throw std::runtime_error("AVI: nur 16-Bit-PCM");
        pcm_.resize(data.size / 2);
        for (size_t i = 0; i < pcm_.size(); ++i) pcm_[i] = data.read<int16_t>(i * 2);
        frames = pcm_.size() / stream_.channels;
    } else {
        // Ein Datenblock enthält mehrere ADPCM-Blöcke zu block_align Byte, der letzte darf kürzer sein.
        for (size_t p = 0; p < data.size; p += stream_.block_align) {
            size_t n = std::min<size_t>(stream_.block_align, data.size - p);
            const auto decode = stream_.wave_format == 2 ? decode_ms_adpcm_block : decode_ima_adpcm_block;
            frames += decode(data.sub(p, n), stream_.channels, pcm_);
        }
    }
    if (cb) {
        PcmBlock b;
        b.track = track_;
        b.sample_rate = stream_.sample_rate;
        b.channels = stream_.channels;
        b.samples = pcm_.data();
        b.frames = frames;
        b.start_seconds = double(frames_done_) / double(stream_.sample_rate);
        cb(b);
    }
    frames_done_ += frames;
    return true;
}

}  // namespace silver
