#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "video/pcm.h"

namespace silver {

// AVI-Filme (4 Dateien unter intro/: intro, info, out2, outcomp). Aufbau nach der öffentlichen Beschreibung von
// Microsoft ("AVI RIFF File Reference": RIFF 'AVI ', LIST 'hdrl' mit 'avih' und je Strom LIST 'strl' mit 'strh'
// und 'strf', LIST 'movi' mit den Datenblöcken 'NNdc'/'NNdb'/'NNwb', danach 'idx1').
//
// Belegt an allen 4 Dateien (tests/test_video.cpp): Strom 0 Video "vids"/"IV32" (Intel Indeo Video 3.2,
// BITMAPINFOHEADER mit Kompression "IV32", 24 Bit), 25 Bilder/s; Strom 1 Ton "auds" mit WAVE_FORMAT_IMA_ADPCM
// (0x11), 4 Bit, Stereo, 22.050 Hz (info) oder 44.100 Hz (übrige). Der Ton wird hier dekodiert, das Video nicht
// (Indeo 3 ist offen, Plan in docs/module-video.md).

struct AviMainHeader {  // 'avih' (AVIMAINHEADER ohne fcc/cb)
    uint32_t micro_sec_per_frame = 0;
    uint32_t max_bytes_per_sec = 0;
    uint32_t padding_granularity = 0;
    uint32_t flags = 0;
    uint32_t total_frames = 0;
    uint32_t initial_frames = 0;
    uint32_t streams = 0;
    uint32_t suggested_buffer = 0;
    uint32_t width = 0;
    uint32_t height = 0;
};

struct AviChunk {
    uint32_t offset = 0;  // Lage der Nutzdaten in der Datei
    uint32_t size = 0;
};

struct AviStream {
    std::string type;     // strh fccType: "vids", "auds"
    std::string handler;  // strh fccHandler, bei Video der Codec ("IV32")
    uint32_t scale = 0, rate = 0, start = 0, length = 0, suggested_buffer = 0, quality = 0, sample_size = 0;
    std::vector<uint8_t> format;   // strf roh
    std::vector<AviChunk> chunks;  // Datenblöcke dieses Stroms in Dateireihenfolge

    // Video (BITMAPINFOHEADER)
    int32_t bmp_width = 0, bmp_height = 0;
    uint16_t bmp_bit_count = 0;
    std::string bmp_compression;  // FourCC
    // Ton (WAVEFORMATEX)
    uint16_t wave_format = 0, channels = 0, block_align = 0, bits_per_sample = 0, samples_per_block = 0;
    uint32_t sample_rate = 0, avg_bytes_per_sec = 0;

    double frames_per_second() const { return scale ? double(rate) / double(scale) : 0; }
};

struct AviFile {
    AviMainHeader header;
    std::vector<AviStream> streams;
    size_t index_entries = 0;  // Einträge in 'idx1' (0, wenn es fehlt)
};

// Liest Kopf, Ströme und die Lage aller Datenblöcke ('movi' wird einmal durchlaufen, die Daten selbst nicht
// kopiert). Wirft bei Formatfehlern.
AviFile parse_avi(ByteView file);

// IMA ADPCM (WAVE_FORMAT_IMA_ADPCM 0x11), Blockaufbau nach Microsofts "Multimedia Standards Update" (1994):
// je Kanal 4 Byte Kopf (s16 Startwert, u8 Schrittindex, u8 0), dann je Kanal abwechselnd 4 Byte mit 8 Werten,
// untere Hälfte zuerst. Schritt- und Indextabelle aus der IMA-Empfehlung (1992). Ein Block ergibt
// 1 + (Blockgröße - 4 x Kanäle) x 2 / Kanäle Werte je Kanal; ein kürzerer letzter Block entsprechend weniger.
// Hängt die Werte verschränkt an out an und liefert die Zahl der Abtastzeitpunkte.
size_t decode_ima_adpcm_block(ByteView block, int channels, std::vector<int16_t>& out);

// Microsoft ADPCM (WAVE_FORMAT_ADPCM 2), from Microsoft's "Multimedia Data Standards Update" (1994): used by intro.avi
// of the English and Russian GOG releases (GitHub issue 2). Appends interleaved samples to out and returns the samples
// per channel. Only the seven standard coefficient pairs.
size_t decode_ms_adpcm_block(ByteView block, int channels, std::vector<int16_t>& out);

// Spielt den Ton eines AVI-Stroms ab: liefert Datenblock für Datenblock PCM über den Rückruf.
class AviAudioDecoder {
public:
    AviAudioDecoder(ByteView file, const AviStream& stream, int track);
    // Dekodiert den nächsten Datenblock; false am Ende.
    bool next(const PcmCallback& cb);
    void rewind() { chunk_ = 0, frames_done_ = 0; }
    uint64_t frames_done() const { return frames_done_; }

private:
    ByteView file_;
    const AviStream& stream_;
    int track_;
    size_t chunk_ = 0;
    uint64_t frames_done_ = 0;
    std::vector<int16_t> pcm_;
};

}  // namespace silver
