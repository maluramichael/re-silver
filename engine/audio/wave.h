#pragma once
// WAV-Dateien von Silver: sound/*.wav (1.032, Geräusche und Musik) und levels/<gebiet>/<raum>/*.wav (2.199,
// fast nur Sprache), zusammen 3.231. Befund an allen Dateien (tests/test_audio.cpp, docs/module-ton.md):
// RIFF/WAVE mit Formatkennung 1 (PCM 16 Bit, 45 Dateien) oder 0x11 (IMA-ADPCM 4 Bit, 3.186 Dateien), mono oder
// stereo, 11025, 22050 oder 44100 Hz. Kein 8-Bit-PCM, kein MS-ADPCM (Kennung 2); 8 Bit wird trotzdem gelesen.
//
// RIFF/WAVE nach der öffentlichen Microsoft-Beschreibung (Multimedia Programming Interface and Data
// Specifications 1.0, 1991). IMA-ADPCM nach der IMA-Empfehlung "Recommended Practices for Enhancing Digital
// Audio Compatibility in Multimedia Systems" (1992) mit dem Blockaufbau von Microsoft (Kennung 0x11): je Kanal
// ein Kopf aus s16 Startwert, u8 Schrittindex, u8 0; danach je Kanal abwechselnd 4 Byte mit 8 Proben, niedriges
// Halbbyte zuerst. Prüfung gegen einen fremden Dekoder: tests/test_audio.cpp (audio_ima_reference).
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace silver {

enum class WaveCodec : uint16_t { Pcm = 1, ImaAdpcm = 0x11 };

struct WaveFormat {
    WaveCodec codec = WaveCodec::Pcm;
    uint16_t channels = 0;           // 1 oder 2
    uint32_t rate = 0;               // Abtastrate in Hz
    uint16_t bits = 0;               // PCM: 8 oder 16; IMA: 4
    uint16_t block_align = 0;        // Bytes je Block (PCM: je Abtastpunkt)
    uint16_t samples_per_block = 1;  // Abtastpunkte je Kanal und Block (IMA: aus dem fmt-Zusatz, 1017 oder 2041)
};

// Schleife aus einem smpl-Block (Abtastpunkte, Ende einschließlich). Silver: 18 Dateien, alle mit Beginn 0.
struct WaveLoop {
    uint32_t start = 0;
    uint32_t end = 0;
};

// Sicht auf eine WAV-Datei (keine Kopie der Daten).
struct WaveInfo {
    WaveFormat format;
    ByteView data;                    // Inhalt des data-Blocks
    uint32_t frames = 0;              // Abtastpunkte je Kanal, die gespielt werden
    uint32_t block_frames = 0;        // so viele ergeben die Blöcke des data-Blocks
    bool has_fact = false;
    uint32_t fact_frames = 0;         // Wert des fact-Blocks
    std::vector<std::string> chunks;  // Blocknamen in Dateireihenfolge, z. B. "fmt ", "fact", "data", "LIST"
    std::vector<WaveLoop> loops;

    double seconds() const { return format.rate ? double(frames) / format.rate : 0.0; }

    // Wirft std::runtime_error mit Grund, wenn die Datei kein lesbares WAV ist. Bei IMA gilt der fact-Wert als
    // Länge, wenn er nicht größer ist als die Blöcke (belegt: bei 3.097 Dateien ist er kleiner, der letzte Block
    // ist nur teilweise benutzt).
    static WaveInfo parse(ByteView riff);
};

// Dekodiert einen IMA-ADPCM-Block (Microsoft-Aufbau) nach out (verschränkt, channels Werte je Abtastpunkt).
// Ein kurzer letzter Block ergibt entsprechend weniger Abtastpunkte. Gibt die Zahl der Abtastpunkte zurück.
size_t decode_ima_block(ByteView block, uint16_t channels, int16_t* out, size_t max_frames);

// Fortlaufender Dekoder über einer WaveInfo: liefert 16 Bit verschränkt (L R L R bei stereo). Für Streaming
// langer Dateien (Musik bis 309 s, Sprache bis 57 s), die Bytes besitzt er nicht.
class WaveDecoder {
public:
    explicit WaveDecoder(WaveInfo info);

    const WaveInfo& info() const { return info_; }
    uint16_t channels() const { return info_.format.channels; }
    uint32_t frames() const { return info_.frames; }
    uint32_t position() const { return pos_; }

    // Schreibt bis zu `frames` Abtastpunkte nach out, gibt die Zahl zurück (0 am Ende).
    size_t read(int16_t* out, size_t frames);
    // Springt auf einen Abtastpunkt (IMA: Blockanfang dekodieren, dann vorspulen).
    void seek(uint32_t frame);
    void rewind() { seek(0); }

private:
    void load_block(uint32_t index);

    WaveInfo info_;
    uint32_t pos_ = 0;
    uint32_t block_index_ = UINT32_MAX;  // dekodierter Block in block_
    size_t block_count_ = 0;             // Abtastpunkte in block_
    std::vector<int16_t> block_;
};

// Proben als 16 Bit mit Vorzeichen, verschränkt. So mischt der Mischer kurze Töne.
struct SoundClip {
    uint32_t rate = 0;
    uint16_t channels = 0;
    std::vector<int16_t> samples;

    size_t frames() const { return channels ? samples.size() / channels : 0; }
    double seconds() const { return rate ? double(frames()) / rate : 0.0; }
};

// Liest und dekodiert eine ganze WAV-Datei.
std::shared_ptr<const SoundClip> decode_wave(ByteView riff);

// Baut eine WAV-Datei (PCM 16 Bit) aus verschränkten Proben, z. B. für Prüfdateien nach .local/.
std::vector<uint8_t> encode_wav(const int16_t* samples, size_t frames, uint16_t channels, uint32_t rate);

}  // namespace silver
