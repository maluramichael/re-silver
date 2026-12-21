#include "audio/wave.h"

#include <algorithm>
#include <stdexcept>

namespace silver {
namespace {

// Schrittweiten und Indexänderungen der IMA-Empfehlung (1992), Tabellen dort abgedruckt.
const int16_t kImaStep[89] = {7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,   21,    23,
                              25,    28,    31,    34,    37,    41,    45,    50,    55,    60,    66,   73,    80,
                              88,    97,    107,   118,   130,   143,   157,   173,   190,   209,   230,  253,   279,
                              307,   337,   371,   408,   449,   494,   544,   598,   658,   724,   796,  876,   963,
                              1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,  2272,  2499,  2749, 3024,  3327,
                              3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,  9493, 10442, 11487,
                              12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
const int8_t kImaIndex[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

struct ImaChannel {
    int predictor = 0;
    int index = 0;

    int16_t step(unsigned nibble) {
        const int s = kImaStep[index];
        int diff = s >> 3;
        if (nibble & 1) diff += s >> 2;
        if (nibble & 2) diff += s >> 1;
        if (nibble & 4) diff += s;
        predictor += (nibble & 8) ? -diff : diff;
        predictor = (std::max)(-32768, (std::min)(32767, predictor));
        index = (std::max)(0, (std::min)(88, index + kImaIndex[nibble & 7]));
        return int16_t(predictor);
    }
};

// Abtastpunkte je Kanal, die `bytes` Blockbytes ergeben (Kopf zählt als erster Punkt). Stereo braucht volle
// 8-Byte-Gruppen, mono ergibt je Byte zwei Punkte.
uint32_t ima_frames_in(size_t bytes, uint16_t channels) {
    const size_t head = 4u * channels;
    if (bytes < head) return 0;
    const size_t body = bytes - head;
    if (channels == 1) return uint32_t(1 + body * 2);
    return uint32_t(1 + (body / (4u * channels)) * 8);
}

void put_u32(std::vector<uint8_t>& out, uint32_t v) {
    for (int i = 0; i < 4; ++i) out.push_back(uint8_t(v >> (8 * i)));
}
void put_u16(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(uint8_t(v));
    out.push_back(uint8_t(v >> 8));
}
void put_tag(std::vector<uint8_t>& out, const char* tag) {
    out.insert(out.end(), tag, tag + 4);
}

}  // namespace

WaveInfo WaveInfo::parse(ByteView riff) {
    if (riff.size < 12 || std::memcmp(riff.data, "RIFF", 4) != 0 || std::memcmp(riff.data + 8, "WAVE", 4) != 0)
        throw std::runtime_error("WAV: kein RIFF/WAVE-Kopf");
    // Die RIFF-Länge zählt ab Byte 8; ist sie zu groß, gilt das Dateiende.
    const uint32_t riff_size = riff.read<uint32_t>(4);
    // RIFF length 0: a header that was never finished (Russian GOG release, verdante/exbarrac/vftnm1.wav). The data
    // block then has length 0 too and the samples follow up to the end of the file.
    const bool unfinished = riff_size == 0;
    const size_t end = (!unfinished && riff_size <= riff.size - 8) ? size_t(riff_size) + 8 : riff.size;

    WaveInfo w;
    bool have_fmt = false, have_data = false;
    uint16_t tag_value = 0;
    size_t pos = 12;
    while (pos + 8 <= end) {
        const std::string tag(reinterpret_cast<const char*>(riff.data + pos), 4);
        uint32_t size = riff.read<uint32_t>(pos + 4);
        if (unfinished && size == 0 && tag == "data") size = uint32_t(end - pos - 8);
        if (size > end - pos - 8) throw std::runtime_error("WAV: Block \"" + tag + "\" reicht über das Dateiende");
        const ByteView body = riff.sub(pos + 8, size);
        w.chunks.push_back(tag);
        if (tag == "fmt ") {
            if (size < 16) throw std::runtime_error("WAV: fmt-Block zu kurz");
            tag_value = body.read<uint16_t>(0);
            w.format.channels = body.read<uint16_t>(2);
            w.format.rate = body.read<uint32_t>(4);
            w.format.block_align = body.read<uint16_t>(12);
            w.format.bits = body.read<uint16_t>(14);
            if (tag_value == uint16_t(WaveCodec::ImaAdpcm)) {
                // Zusatz: u16 Zusatzlänge (2), u16 Abtastpunkte je Block.
                if (size < 20 || body.read<uint16_t>(16) < 2) throw std::runtime_error("WAV: IMA-fmt ohne Zusatz");
                w.format.samples_per_block = body.read<uint16_t>(18);
            }
            have_fmt = true;
        } else if (tag == "fact" && size >= 4) {
            w.has_fact = true;
            w.fact_frames = body.read<uint32_t>(0);
        } else if (tag == "data") {
            w.data = body;
            have_data = true;
        } else if (tag == "smpl" && size >= 36) {
            // Kopf 9 x u32, Schleifenzahl in Feld 7; je Schleife 6 x u32 (Kennung, Art, Beginn, Ende, Bruch, Zahl).
            const uint32_t n = body.read<uint32_t>(28);
            for (uint32_t i = 0; i < n && 36 + 24 * size_t(i + 1) <= size; ++i)
                w.loops.push_back({body.read<uint32_t>(36 + 24 * i + 8), body.read<uint32_t>(36 + 24 * i + 12)});
        }
        pos += 8 + size + (size & 1u);  // Blöcke sind auf gerade Längen aufgefüllt
    }
    if (!have_fmt || !have_data) throw std::runtime_error("WAV: fmt- oder data-Block fehlt");
    WaveFormat& f = w.format;
    if (f.channels < 1 || f.channels > 2)
        throw std::runtime_error("WAV: " + std::to_string(f.channels) + " Kanäle nicht unterstützt");
    if (f.rate < 4000 || f.rate > 96000)
        throw std::runtime_error("WAV: unplausible Abtastrate " + std::to_string(f.rate));

    if (tag_value == uint16_t(WaveCodec::Pcm)) {
        f.codec = WaveCodec::Pcm;
        if (f.bits != 8 && f.bits != 16) throw std::runtime_error("WAV: PCM mit " + std::to_string(f.bits) + " Bit");
        f.block_align = uint16_t(f.channels * (f.bits / 8));
        f.samples_per_block = 1;
        w.block_frames = uint32_t(w.data.size / f.block_align);
    } else if (tag_value == uint16_t(WaveCodec::ImaAdpcm)) {
        f.codec = WaveCodec::ImaAdpcm;
        if (f.bits != 4) throw std::runtime_error("WAV: IMA-ADPCM mit " + std::to_string(f.bits) + " Bit");
        if (f.block_align < 4u * f.channels || f.samples_per_block != ima_frames_in(f.block_align, f.channels))
            throw std::runtime_error("WAV: IMA-Blockgröße passt nicht zu den Abtastpunkten je Block");
        const size_t full = w.data.size / f.block_align;
        w.block_frames = uint32_t(full * f.samples_per_block + ima_frames_in(w.data.size % f.block_align, f.channels));
    } else {
        throw std::runtime_error("WAV: Formatkennung " + std::to_string(tag_value) + " nicht unterstützt");
    }
    w.frames = (w.has_fact && w.fact_frames <= w.block_frames) ? w.fact_frames : w.block_frames;
    return w;
}

size_t decode_ima_block(ByteView block, uint16_t channels, int16_t* out, size_t max_frames) {
    const size_t frames = (std::min)(size_t(ima_frames_in(block.size, channels)), max_frames);
    if (frames == 0) return 0;
    ImaChannel ch[2];
    for (uint16_t c = 0; c < channels; ++c) {
        ch[c].predictor = block.read<int16_t>(4u * c);
        const uint8_t index = block.read<uint8_t>(4u * c + 2);
        if (index > 88) throw std::runtime_error("WAV: IMA-Schrittindex " + std::to_string(index) + " über 88");
        ch[c].index = index;
        out[c] = int16_t(ch[c].predictor);
    }
    const uint8_t* p = block.data + 4u * channels;
    if (channels == 1) {
        for (size_t i = 1; i < frames; i += 2) {
            const uint8_t b = *p++;
            out[i] = ch[0].step(b & 0x0f);
            if (i + 1 < frames) out[i + 1] = ch[0].step(b >> 4);
        }
    } else {
        // Je Gruppe: 4 Byte linker Kanal (8 Punkte), 4 Byte rechter Kanal (8 Punkte).
        for (size_t first = 1; first < frames; first += 8) {
            for (uint16_t c = 0; c < channels; ++c) {
                for (size_t k = 0; k < 4; ++k) {
                    const uint8_t b = *p++;
                    const size_t i = first + 2 * k;
                    if (i < frames) out[i * channels + c] = ch[c].step(b & 0x0f);
                    if (i + 1 < frames) out[(i + 1) * channels + c] = ch[c].step(b >> 4);
                }
            }
        }
    }
    return frames;
}

WaveDecoder::WaveDecoder(WaveInfo info) : info_(std::move(info)) {
    if (info_.format.codec == WaveCodec::ImaAdpcm)
        block_.resize(size_t(info_.format.samples_per_block) * info_.format.channels);
}

void WaveDecoder::load_block(uint32_t index) {
    if (block_index_ == index) return;
    const WaveFormat& f = info_.format;
    const size_t offset = size_t(index) * f.block_align;
    const size_t bytes = (std::min)(size_t(f.block_align), info_.data.size - offset);
    block_count_ = decode_ima_block(info_.data.sub(offset, bytes), f.channels, block_.data(), f.samples_per_block);
    block_index_ = index;
}

size_t WaveDecoder::read(int16_t* out, size_t frames) {
    const WaveFormat& f = info_.format;
    const uint16_t ch = f.channels;
    frames = (std::min)(frames, size_t(info_.frames - pos_));
    size_t done = 0;
    while (done < frames) {
        if (f.codec == WaveCodec::Pcm) {
            const size_t count = frames - done;
            const uint8_t* src = info_.data.data + size_t(pos_) * f.block_align;
            if (f.bits == 16) {
                std::memcpy(out + done * ch, src, count * ch * 2);
            } else {
                // 8 Bit WAV ist vorzeichenlos mit Mitte 128.
                for (size_t i = 0; i < count * ch; ++i) out[done * ch + i] = int16_t((int(src[i]) - 128) * 256);
            }
            done += count;
            pos_ += uint32_t(count);
        } else {
            const uint32_t index = pos_ / f.samples_per_block;
            const size_t within = pos_ % f.samples_per_block;
            load_block(index);
            if (within >= block_count_) throw std::runtime_error("WAV: IMA-Block kürzer als erwartet");
            const size_t count = (std::min)(frames - done, block_count_ - within);
            std::memcpy(out + done * ch, block_.data() + within * ch, count * ch * 2);
            done += count;
            pos_ += uint32_t(count);
        }
    }
    return done;
}

void WaveDecoder::seek(uint32_t frame) {
    pos_ = (std::min)(frame, info_.frames);
}

std::shared_ptr<const SoundClip> decode_wave(ByteView riff) {
    WaveDecoder dec(WaveInfo::parse(riff));
    auto clip = std::make_shared<SoundClip>();
    clip->rate = dec.info().format.rate;
    clip->channels = dec.channels();
    clip->samples.resize(size_t(dec.frames()) * dec.channels());
    const size_t got = dec.read(clip->samples.data(), dec.frames());
    if (got != dec.frames()) throw std::runtime_error("WAV: weniger Abtastpunkte dekodiert als angegeben");
    return clip;
}

std::vector<uint8_t> encode_wav(const int16_t* samples, size_t frames, uint16_t channels, uint32_t rate) {
    const uint32_t data_bytes = uint32_t(frames * channels * 2);
    std::vector<uint8_t> out;
    out.reserve(44 + data_bytes);
    put_tag(out, "RIFF");
    put_u32(out, 36 + data_bytes);
    put_tag(out, "WAVE");
    put_tag(out, "fmt ");
    put_u32(out, 16);
    put_u16(out, uint16_t(WaveCodec::Pcm));
    put_u16(out, channels);
    put_u32(out, rate);
    put_u32(out, rate * channels * 2);
    put_u16(out, uint16_t(channels * 2));
    put_u16(out, 16);
    put_tag(out, "data");
    put_u32(out, data_bytes);
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(samples);
    out.insert(out.end(), bytes, bytes + data_bytes);
    return out;
}

}  // namespace silver
