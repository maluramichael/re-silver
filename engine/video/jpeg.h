#pragma once
#include <cstdint>
#include <vector>

#include "core/bytes.h"

namespace silver {

// Baseline-JPEG-Dekoder für die gewandelten Filme (Motion-JPEG in AVI, tools/convert-videos.ps1,
// docs/module-video.md). Nach der öffentlichen Norm ITU-T T.81 / ISO/IEC 10918-1 (1992) eigenständig geschrieben:
// Marker und Segmente (Anhang B), Huffman-Tabellen und Dekodierung (Anhang C und F.2.2), Zickzack-Folge
// (Abbildung A.6, hier aus der Diagonalregel erzeugt), inverse DCT (Formel A.3.3, hier als getrennte 1-D-Rechnung
// mit Gerade/Ungerade-Zerlegung in Festkomma) und die YCbCr-Umrechnung nach JFIF 1.02 (C-Cube 1992).
//
// Unterstützt: sequenziell mit Huffman (SOF0, SOF1), 8 Bit, 1 oder 3 Komponenten, Abtastfaktoren 1, 2 oder 4
// (Verhältnis zur größten Komponente als Zweierpotenz), Quantisierungstabellen in 8 oder 16 Bit, Restart-Marker
// (DRI, RSTn), verschachtelte und einzelne Scans. Nicht: progressiv, arithmetisch, verlustfrei, 12 Bit.
// Tabellen aus DQT und DHT bleiben über Bilder hinweg gültig (MJPEG darf sie in Folgebildern weglassen); ein Bild
// ohne DHT und ohne vorherige Tabellen wird abgelehnt (die Standardtabellen aus Anhang K sind nicht eingebaut,
// ffmpeg schreibt DHT in jedes Bild, belegt an den gewandelten Filmen).
// Farbunterabtastung wird beim Umrechnen durch Wiederholen aufgefüllt (nächster Nachbar).
class JpegDecoder {
public:
    JpegDecoder();

    // Dekodiert ein Bild nach out (Breite x Höhe, 0x00RRGGBB wie gfx/Surface). Wirft bei Formatfehlern.
    void decode(ByteView jpeg, std::vector<uint32_t>& out);
    int width() const { return width_; }
    int height() const { return height_; }
    // Zahl der Komponenten und Abtastfaktoren des letzten Bilds (für Tests und Log).
    int components() const { return int(comps_.size()); }
    int sampling_h(int c) const { return comps_[size_t(c)].h; }
    int sampling_v(int c) const { return comps_[size_t(c)].v; }

private:
    struct Huffman {
        bool defined = false;
        uint8_t lut_len[512] = {};   // schnelle Suche über 9 Bit: Codelänge (0 = länger)
        uint8_t lut_sym[512] = {};
        int32_t maxcode[18] = {};    // T.81 F.2.2.3: größter Code je Länge (-1: keiner)
        int32_t valptr[17] = {};
        int32_t mincode[17] = {};
        uint8_t values[256] = {};
    };
    struct Component {
        int id = 0, h = 1, v = 1, tq = 0;
        int td = 0, ta = 0;          // Huffman-Tabellen im laufenden Scan
        int pred = 0;                // DC-Vorhersage
        int bw = 0, bh = 0;          // Blöcke je Zeile/Spalte im Puffer (auf MCU aufgerundet)
        std::vector<uint8_t> plane;  // bw*8 x bh*8 Abtastwerte
    };

    void read_dqt(ByteView seg);
    void read_dht(ByteView seg);
    void read_sof(ByteView seg);
    size_t read_sos(ByteView data, size_t seg_start, size_t seg_len);  // liefert Lage hinter den Entropiedaten
    void decode_block(Component& c, int x, int y);
    void idct_store(const int32_t* coef, uint8_t* out, int stride);
    void convert(std::vector<uint32_t>& out) const;

    // Bitleser über den Entropiedaten (Bytestopfen 0xFF00, Halt an Markern)
    void fill();
    int bits(int n);
    int decode(const Huffman& h);
    void restart(ByteView data);

    uint16_t quant_[4][64] = {};     // in Zickzack-Folge wie im Segment
    bool quant_defined_[4] = {};
    Huffman dc_[4], ac_[4];
    std::vector<Component> comps_;
    int width_ = 0, height_ = 0;
    int hmax_ = 1, vmax_ = 1;
    int restart_interval_ = 0;
    bool frame_ = false;

    const uint8_t* src_ = nullptr;
    size_t src_size_ = 0, pos_ = 0;
    uint32_t acc_ = 0;
    int acc_bits_ = 0;
    bool marker_ = false;            // Marker erreicht: weitere Bits sind 0
};

}  // namespace silver
