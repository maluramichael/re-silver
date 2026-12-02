#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "assets/image.h"
#include "core/bytes.h"
#include "video/pcm.h"

namespace silver {

// Smacker-Filme (.smk, 362 Dateien: Zwischensequenzen unter intro/, Raumanimationen in den Raumordnern).
// Formatwissen aus der öffentlichen Beschreibung "Smacker" im MultimediaWiki (wiki.multimedia.cx); zur Klärung
// einzelner Stellen (Escape-Werte der großen Bäume, Rücksetzen je Bild, Reihenfolge der Pixel im Vollblock) den
// LGPL-Dekoder in FFmpeg (libavcodec/smacker.c) gelesen, nichts übernommen. Eigene Befunde: docs/module-video.md.
//
// Datei (little-endian):
//   Kopf 104 Byte      "SMK2"/"SMK4", Breite, Höhe, Bildzahl, Bildrate, Flags, 7 x Tongröße, Baumgröße,
//                      4 x Tabellengröße (MMap, MClr, Full, Type), 7 x Tonrate, 1 x frei
//   Bildgrößen         (Bildzahl + Ringbild) x u32, untere 2 Bit sind Flags (Bit 0 Schlüsselbild)
//   Bildarten          (Bildzahl + Ringbild) x u8: Bit 0 Palette, Bit 1 bis 7 Tonspur 0 bis 6
//   Bäume              Baumgröße Byte, ein Bitstrom mit den vier großen Huffman-Bäumen
//   Bilder             je Bild: [Palette] [Tonspuren] Videobitstrom
// Belegt an allen 362 Dateien (tests/test_video.cpp): nur SMK2, keine Tonspur, Kopf + Tabellen + Bäume + Bilder
// ergeben genau die Dateigröße, jedes Bild dekodiert, der Bitstrom geht bis auf weniger als 32 Bit auf; die Bilder
// von 361 Dateien sind pixelgleich mit ffmpeg 7.1.1 (einmaliger Abgleich, docs/module-video.md).

struct SmackerHeader {
    int version = 2;              // 2 ("SMK2") oder 4 ("SMK4")
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t frames = 0;          // ohne Ringbild
    int32_t frame_rate = 0;       // > 0: ms je Bild, < 0: -1/100 ms je Bild, 0: 10 Bilder/s
    uint32_t flags = 0;           // Bit 0 Ringbild, Bit 1 Y-verschränkt, Bit 2 Y-verdoppelt (laut Wiki)
    uint32_t audio_size[7] = {};
    uint32_t trees_size = 0;
    uint32_t table_size[4] = {};  // MMap, MClr, Full, Type (Speicherbedarf der Bäume im Original)
    uint32_t audio_rate[7] = {};  // Bit 31 gepackt, 30 vorhanden, 29 16 Bit, 28 Stereo, 27/26 Bink, Rest Hz

    bool has_ring_frame() const { return flags & 1; }
    // Millisekunden je Bild nach der Regel oben.
    double frame_ms() const;
};

constexpr size_t kSmackerHeaderSize = 104;

SmackerHeader parse_smacker_header(ByteView file);

struct SmackerAudioTrack {
    bool present = false;
    bool compressed = false;
    bool is16 = false;
    bool stereo = false;
    uint32_t rate = 0;
};

// Dekodiert einen Film Bild für Bild. Die Datei (ByteView) muss leben, solange der Dekoder lebt.
// Ablauf: next_frame() dekodiert das nächste Bild in image()/palette(). Am Ende kann der Film mit loop über das
// Ringbild (Differenz vom letzten zum ersten Bild) ohne neues Dekodieren von vorn weiterlaufen; Filme ohne
// Ringbild springen dann zurück und dekodieren Bild 0 neu.
class SmackerDecoder {
public:
    explicit SmackerDecoder(ByteView file);
    ~SmackerDecoder();
    SmackerDecoder(const SmackerDecoder&) = delete;
    SmackerDecoder& operator=(const SmackerDecoder&) = delete;

    const SmackerHeader& header() const { return header_; }
    int width() const { return int(header_.width); }
    int height() const { return int(header_.height); }
    int frame_count() const { return int(header_.frames); }
    double frame_ms() const { return header_.frame_ms(); }
    const SmackerAudioTrack& audio_track(int i) const { return audio_[i]; }

    // Ton: mit Rückruf werden die Tonspuren beim Dekodieren mitgeliefert, sonst übersprungen.
    void set_audio_callback(PcmCallback cb) { audio_cb_ = std::move(cb); }

    // Dekodiert das nächste Bild. false am Ende, wenn loop aus ist. Wirft bei Formatfehlern.
    bool next_frame(bool loop = false);
    // Nummer des zuletzt dekodierten Bilds (0 bis frame_count()-1), -1 vor dem ersten.
    int current_frame() const { return current_; }
    void rewind();

    // Bild zum Zeigen: bei Flag Bit 2 (Y-verdoppelt) mit jeder Zeile doppelt, also doppelt so hoch wie im Kopf
    // (nur chains/bigroom8 torch1/torch2; belegt: erst so liegt das Bild an der Skriptlage auf dem Hintergrund).
    const IndexedImage& image() const { return (header_.flags & 4) ? doubled_ : image_; }
    // Bild in der gespeicherten Größe (Kopfmaße).
    const IndexedImage& raw_image() const { return image_; }
    int display_height() const { return image().height; }
    const Palette& palette() const { return palette_; }
    // Reste des Videobitstroms im zuletzt dekodierten Bild in Bit (Prüfwert für den Test: geht der Strom auf?).
    size_t last_unused_bits() const { return unused_bits_; }
    // Zählt Blockarten über alle dekodierten Bilder (Mono, Voll, Leer, Füllung).
    const uint64_t* block_stats() const { return block_stats_; }

    struct Tree;

private:
    void decode_frame(size_t index);
    void decode_palette(ByteView chunk);
    void decode_audio(int track, ByteView chunk, size_t frame_index);
    void decode_video(ByteView data);

    ByteView file_;
    SmackerHeader header_;
    SmackerAudioTrack audio_[7];
    std::vector<uint32_t> frame_offsets_;
    std::vector<uint32_t> frame_sizes_;
    std::vector<uint8_t> frame_types_;
    Tree* trees_[4] = {};  // MMap, MClr, Full, Type
    IndexedImage image_;
    IndexedImage doubled_;
    Palette palette_;
    int current_ = -1;
    bool on_ring_ = false;  // zuletzt das Ringbild dekodiert (zeigt Bild 0)
    size_t unused_bits_ = 0;
    uint64_t block_stats_[4] = {};
    PcmCallback audio_cb_;
};

}  // namespace silver
