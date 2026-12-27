#include "video/jpeg.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>

namespace silver {
namespace {

// Zickzack-Folge (T.81 Abbildung A.6): Lage k der Folge -> Index im 8x8-Block (Zeile * 8 + Spalte). Erzeugt aus
// der Regel: Diagonalen d = Zeile + Spalte nacheinander, gerade d von unten links nach oben rechts, ungerade
// umgekehrt.
struct ZigZag {
    uint8_t to_natural[64 + 16];  // 16 Reserveplätze: ein fehlerhafter Lauf über 63 landet hier statt außerhalb
    ZigZag() {
        int k = 0;
        for (int d = 0; d < 15; ++d) {
            for (int i = 0; i <= d; ++i) {
                int row = (d % 2 == 0) ? d - i : i;
                int col = d - row;
                if (row < 8 && col < 8) to_natural[k++] = uint8_t(row * 8 + col);
            }
        }
        for (int i = 64; i < 80; ++i) to_natural[i] = 63;
    }
};
const ZigZag kZigZag;

// Festkomma-Konstanten der 1-D-IDCT: x[n] = Summe über k von C(k)/2 * X[k] * cos((2n+1) k pi / 16), C(0) = 1/Wurzel 2,
// sonst 1 (T.81 A.3.3, das 2-D-IDCT ist das Produkt zweier solcher Rechnungen). Aus der Formel berechnet, 13 Bit.
constexpr int kConstBits = 13;
constexpr int kMaxSide = 4096;  // as in the other films
// Coefficients of an 8 bit picture stay below 2048. Broken ones are cut here, then both passes fit into 32 bits: the
// constants of one pass add up to at most 21641, 8191 * 21641 / 2^11 * 21641 < 2^31.
constexpr int32_t kMaxCoefficient = 8191;
constexpr int32_t kMaxPrediction = 32767;  // times a quantisation value of 16 bits it still fits
constexpr int kPass1Bits = 2;              // zusätzliche Genauigkeit zwischen den Durchgängen
struct IdctConstants {
    int32_t k[8][8];  // [n][k]
    IdctConstants() {
        const double pi = 3.14159265358979323846;
        for (int n = 0; n < 8; ++n) {
            for (int f = 0; f < 8; ++f) {
                double c = (f == 0 ? std::sqrt(0.5) : 1.0) / 2.0 * std::cos((2 * n + 1) * f * pi / 16.0);
                k[n][f] = int32_t(std::floor(c * (1 << kConstBits) + 0.5));
            }
        }
    }
};
const IdctConstants kIdct;

// Eine 1-D-IDCT über 8 Werte mit Abstand step. Gerade/Ungerade-Zerlegung: x[n] = e[n] + o[n] und
// x[7-n] = e[n] - o[n] (n = 0..3), weil cos((2(7-n)+1) k pi/16) für ungerade k das Vorzeichen wechselt und für
// gerade k gleich bleibt. Den geraden Teil zerlegt dieselbe Überlegung noch einmal (n und 3-n). Ergebnis noch
// mit 2^13 skaliert.
inline void idct_1d(const int32_t* in, int step, int32_t* out) {
    const int32_t x0 = in[0], x1 = in[step], x2 = in[2 * step], x3 = in[3 * step];
    const int32_t x4 = in[4 * step], x5 = in[5 * step], x6 = in[6 * step], x7 = in[7 * step];
    const auto& K = kIdct.k;
    // K[0][0] == K[0][4] (C(0)/2 = cos(pi/4)/2), K[1][4] == -K[0][4]
    const int32_t ee0 = K[0][0] * (x0 + x4), ee1 = K[0][0] * (x0 - x4);
    const int32_t eo0 = K[0][2] * x2 + K[0][6] * x6, eo1 = K[1][2] * x2 + K[1][6] * x6;
    const int32_t e[4] = {ee0 + eo0, ee1 + eo1, ee1 - eo1, ee0 - eo0};
    for (int n = 0; n < 4; ++n) {
        const int32_t o = K[n][1] * x1 + K[n][3] * x3 + K[n][5] * x5 + K[n][7] * x7;
        out[n] = e[n] + o;
        out[7 - n] = e[n] - o;
    }
}

int32_t dequantise(int32_t value, uint16_t factor) {
    return std::clamp(value * int32_t(factor), -kMaxCoefficient, kMaxCoefficient);
}

// EXTEND of T.81 F.2.2.1: `value` of `size` bits (1 to 15), the lower half stands for the negative numbers.
int extend(int value, int size) {
    return value < (1 << (size - 1)) ? value - (1 << size) + 1 : value;
}

inline uint8_t clamp8(int32_t v) {
    return uint8_t(v < 0 ? 0 : (v > 255 ? 255 : v));
}

// YCbCr -> RGB nach JFIF 1.02: R = Y + 1,402 (Cr-128), G = Y - 0,34414 (Cb-128) - 0,71414 (Cr-128),
// B = Y + 1,772 (Cb-128). Volle Spanne 0..255 (yuvj420p beim Wandeln).
struct ColorTables {
    int32_t cr_r[256], cb_b[256], cb_g[256], cr_g[256];
    ColorTables() {
        for (int i = 0; i < 256; ++i) {
            const double d = i - 128;
            cr_r[i] = int32_t(std::floor(1.402 * d + 0.5));
            cb_b[i] = int32_t(std::floor(1.772 * d + 0.5));
            cb_g[i] = int32_t(std::floor(-0.344136 * d * 65536.0 + 0.5));
            cr_g[i] = int32_t(std::floor(-0.714136 * d * 65536.0 + 0.5)) + 32768;  // Rundung für >> 16
        }
    }
};
const ColorTables kColor;

int shift_of(int ratio) {
    switch (ratio) {
        case 1:
            return 0;
        case 2:
            return 1;
        case 4:
            return 2;
        default:
            throw std::runtime_error("JPEG: Abtastverhältnis " + std::to_string(ratio) + " nicht unterstützt");
    }
}

uint16_t be16(ByteView d, size_t at) {
    return uint16_t(d[at] << 8 | d[at + 1]);
}

}  // namespace

JpegDecoder::JpegDecoder() = default;

void JpegDecoder::read_dqt(ByteView seg) {
    size_t p = 0;
    while (p < seg.size) {
        const int pq = seg[p] >> 4, tq = seg[p] & 15;
        ++p;
        if (tq > 3) throw std::runtime_error("JPEG: DQT-Tabelle über 3");
        for (int i = 0; i < 64; ++i) {
            quant_[tq][i] = pq ? be16(seg, p) : seg[p];
            p += pq ? 2 : 1;
        }
        quant_defined_[tq] = true;
    }
}

void JpegDecoder::read_dht(ByteView seg) {
    size_t p = 0;
    while (p < seg.size) {
        const int tc = seg[p] >> 4, th = seg[p] & 15;
        if (tc > 1 || th > 3) throw std::runtime_error("JPEG: DHT-Klasse oder -Nummer ungültig");
        Huffman& h = tc ? ac_[th] : dc_[th];
        h = Huffman();
        uint8_t counts[17] = {};
        int total = 0;
        for (int l = 1; l <= 16; ++l) total += counts[l] = seg[p + size_t(l)];
        p += 17;
        if (total > 256) throw std::runtime_error("JPEG: DHT mit über 256 Codes");
        for (int i = 0; i < total; ++i) h.values[i] = seg[p + size_t(i)];
        p += size_t(total);
        // Codes nach T.81 Anhang C: je Länge fortlaufend, beim Übergang zur nächsten Länge verdoppelt.
        int32_t code = 0, k = 0;
        for (int l = 1; l <= 16; ++l) {
            h.valptr[l] = k;
            h.mincode[l] = code;
            if (code + counts[l] > (1 << l)) throw std::runtime_error("JPEG: DHT-Codes passen nicht in ihre Länge");
            for (int i = 0; i < counts[l]; ++i, ++k, ++code) {
                if (l <= 9) {
                    const int first = code << (9 - l), n = 1 << (9 - l);
                    for (int j = 0; j < n; ++j) {
                        h.lut_len[first + j] = uint8_t(l);
                        h.lut_sym[first + j] = h.values[k];
                    }
                }
            }
            h.maxcode[l] = counts[l] ? code - 1 : -1;
            code <<= 1;
        }
        h.maxcode[17] = 0x7fffffff;
        h.defined = true;
    }
}

void JpegDecoder::read_sof(ByteView seg) {
    if (seg[0] != 8) throw std::runtime_error("JPEG: nur 8 Bit Genauigkeit");
    height_ = be16(seg, 1);
    width_ = be16(seg, 3);
    const int n = seg[5];
    if (width_ == 0 || height_ == 0) throw std::runtime_error("JPEG: Bildmaß 0 (DNL nicht unterstützt)");
    if (width_ > kMaxSide || height_ > kMaxSide) throw std::runtime_error("JPEG: Bildmaß unplausibel");
    if (n != 1 && n != 3) throw std::runtime_error("JPEG: nur 1 oder 3 Komponenten");
    comps_.assign(size_t(n), Component());
    hmax_ = vmax_ = 1;
    for (int i = 0; i < n; ++i) {
        Component& c = comps_[size_t(i)];
        c.id = seg[6 + size_t(i) * 3];
        c.h = seg[7 + size_t(i) * 3] >> 4;
        c.v = seg[7 + size_t(i) * 3] & 15;
        c.tq = seg[8 + size_t(i) * 3];
        if (c.h < 1 || c.h > 4 || c.v < 1 || c.v > 4 || c.tq > 3) throw std::runtime_error("JPEG: Komponente ungültig");
        hmax_ = std::max(hmax_, c.h);
        vmax_ = std::max(vmax_, c.v);
    }
    if (n == 1) comps_[0].h = comps_[0].v = hmax_ = vmax_ = 1;  // eine Komponente: Faktoren ohne Bedeutung (A.2.2)
    const int mcux = (width_ + 8 * hmax_ - 1) / (8 * hmax_), mcuy = (height_ + 8 * vmax_ - 1) / (8 * vmax_);
    for (Component& c : comps_) {
        shift_of(hmax_ / c.h);
        shift_of(vmax_ / c.v);
        if (hmax_ % c.h || vmax_ % c.v) throw std::runtime_error("JPEG: Abtastfaktoren nicht ganzzahlig");
        c.bw = mcux * c.h;
        c.bh = mcuy * c.v;
        c.plane.assign(size_t(c.bw) * 8 * size_t(c.bh) * 8, 0);
    }
    frame_ = true;
}

void JpegDecoder::fill() {
    while (acc_bits_ <= 24) {
        uint32_t b = 0;
        if (!marker_ && pos_ < src_size_) {
            b = src_[pos_];
            if (b == 0xFF) {
                const uint8_t next = pos_ + 1 < src_size_ ? src_[pos_ + 1] : 0xD9;
                if (next == 0x00) {
                    pos_ += 2;  // gestopftes 0xFF
                } else {
                    marker_ = true;  // Marker: nicht verbrauchen, ab hier Nullen
                    b = 0;
                }
            } else {
                ++pos_;
            }
        }
        acc_ = (acc_ << 8) | b;
        acc_bits_ += 8;
    }
}

int JpegDecoder::bits(int n) {
    if (n == 0) return 0;
    if (acc_bits_ < n) fill();
    acc_bits_ -= n;
    return int((acc_ >> acc_bits_) & ((1u << n) - 1));
}

int JpegDecoder::decode(const Huffman& h) {
    if (acc_bits_ < 16) fill();
    const uint32_t peek = (acc_ >> (acc_bits_ - 9)) & 511;
    if (const int len = h.lut_len[peek]) {
        acc_bits_ -= len;
        return h.lut_sym[peek];
    }
    // Längere Codes nach T.81 F.2.2.3 (DECODE): Bit für Bit, bis der Code höchstens maxcode der Länge ist.
    int32_t code = int32_t(peek);
    acc_bits_ -= 9;
    for (int l = 10; l <= 16; ++l) {
        code = (code << 1) | bits(1);
        if (code <= h.maxcode[l]) return h.values[h.valptr[l] + code - h.mincode[l]];
    }
    throw std::runtime_error("JPEG: ungültiger Huffman-Code");
}

void JpegDecoder::restart(ByteView data) {
    // Restbits verwerfen, Marker RSTn überspringen, Vorhersagen zurücksetzen (T.81 F.2.1.3, E.2.4).
    acc_ = 0;
    acc_bits_ = 0;
    marker_ = false;
    while (pos_ + 1 < data.size && !(data[pos_] == 0xFF && data[pos_ + 1] >= 0xD0 && data[pos_ + 1] <= 0xD7)) {
        if (data[pos_] == 0xFF && data[pos_ + 1] != 0x00 && data[pos_ + 1] != 0xFF)
            throw std::runtime_error("JPEG: Restart-Marker fehlt");
        ++pos_;
    }
    if (pos_ + 1 >= data.size) throw std::runtime_error("JPEG: Restart-Marker fehlt");
    pos_ += 2;
    for (Component& c : comps_) c.pred = 0;
}

void JpegDecoder::decode_block(Component& c, int bx, int by) {
    int32_t coef[64];
    std::memset(coef, 0, sizeof(coef));
    const uint16_t* q = quant_[c.tq];
    const Huffman& dc = dc_[c.td];
    const Huffman& ac = ac_[c.ta];
    // DC: Kategorie s, dann s Bits als Differenz (EXTEND, T.81 F.2.2.1)
    const int s = decode(dc);
    if (s > 11) throw std::runtime_error("JPEG: DC-Kategorie über 11");
    const int diff = s ? extend(bits(s), s) : 0;
    c.pred = std::clamp(c.pred + diff, -kMaxPrediction, kMaxPrediction);
    coef[0] = dequantise(c.pred, q[0]);
    // AC: Lauflänge und Größe je Symbol, 0x00 Blockende, 0xF0 sechzehn Nullen (F.2.2.2)
    for (int k = 1; k < 64;) {
        const int rs = decode(ac);
        const int r = rs >> 4, sz = rs & 15;
        if (sz == 0) {
            if (r != 15) break;
            k += 16;
            continue;
        }
        k += r;
        if (k > 63) throw std::runtime_error("JPEG: AC-Lauf über das Blockende");
        coef[kZigZag.to_natural[k]] = dequantise(extend(bits(sz), sz), q[k]);
        ++k;
    }
    const int stride = c.bw * 8;
    idct_store(coef, c.plane.data() + size_t(by) * 8 * size_t(stride) + size_t(bx) * 8, stride);
}

void JpegDecoder::idct_store(const int32_t* coef, uint8_t* out, int stride) {
    int32_t tmp[64];
    int32_t col[8];
    // Durchgang 1: Spalten. Spalten nur mit DC-Wert ergeben acht gleiche Werte.
    for (int c = 0; c < 8; ++c) {
        const int32_t* in = coef + c;
        if (!(in[8] | in[16] | in[24] | in[32] | in[40] | in[48] | in[56])) {
            const int32_t v =
                (in[0] * kIdct.k[0][0] + (1 << (kConstBits - kPass1Bits - 1))) >> (kConstBits - kPass1Bits);
            for (int r = 0; r < 8; ++r) tmp[r * 8 + c] = v;
            continue;
        }
        idct_1d(in, 8, col);
        for (int r = 0; r < 8; ++r)
            tmp[r * 8 + c] = (col[r] + (1 << (kConstBits - kPass1Bits - 1))) >> (kConstBits - kPass1Bits);
    }
    // Durchgang 2: Zeilen, dann +128 (Pegelverschiebung, A.3.1) und auf 0..255 begrenzen.
    const int shift = kConstBits + kPass1Bits;
    for (int r = 0; r < 8; ++r) {
        const int32_t* in = tmp + r * 8;
        uint8_t* o = out + size_t(r) * size_t(stride);
        if (!(in[1] | in[2] | in[3] | in[4] | in[5] | in[6] | in[7])) {
            const uint8_t v = clamp8(((in[0] * kIdct.k[0][0] + (1 << (shift - 1))) >> shift) + 128);
            std::memset(o, v, 8);
            continue;
        }
        idct_1d(in, 1, col);
        for (int i = 0; i < 8; ++i) o[i] = clamp8(((col[i] + (1 << (shift - 1))) >> shift) + 128);
    }
}

size_t JpegDecoder::read_sos(ByteView data, size_t seg_start, size_t seg_len) {
    if (!frame_) throw std::runtime_error("JPEG: SOS vor SOF");
    ByteView seg = data.sub(seg_start, seg_len);
    const int ns = seg[0];
    if (ns < 1 || ns > int(comps_.size())) throw std::runtime_error("JPEG: SOS mit ungültiger Komponentenzahl");
    std::vector<Component*> scan;
    for (int i = 0; i < ns; ++i) {
        const int id = seg[1 + size_t(i) * 2], t = seg[2 + size_t(i) * 2];
        Component* c = nullptr;
        for (Component& k : comps_)
            if (k.id == id) c = &k;
        if (!c) throw std::runtime_error("JPEG: SOS nennt unbekannte Komponente");
        c->td = t >> 4;
        c->ta = t & 15;
        if (c->td > 3 || c->ta > 3 || !dc_[c->td].defined || !ac_[c->ta].defined)
            throw std::runtime_error("JPEG: Huffman-Tabelle fehlt");
        if (!quant_defined_[c->tq]) throw std::runtime_error("JPEG: Quantisierungstabelle fehlt");
        c->pred = 0;
        scan.push_back(c);
    }
    const size_t tail = 1 + size_t(ns) * 2;
    if (seg[tail] != 0 || seg[tail + 1] != 63 || seg[tail + 2] != 0)
        throw std::runtime_error("JPEG: nur sequenzielle Scans (Ss 0, Se 63, Ah/Al 0)");

    src_ = data.data;
    src_size_ = data.size;
    pos_ = seg_start + seg_len;
    acc_ = 0;
    acc_bits_ = 0;
    marker_ = false;

    int mcux, mcuy;
    if (ns == 1) {
        // Einzelner Scan: ein Block je MCU, so viele Blöcke, wie die Komponente Bildpunkte hat (A.2.2).
        const Component& c = *scan[0];
        const int cw = (width_ * c.h + hmax_ - 1) / hmax_, ch = (height_ * c.v + vmax_ - 1) / vmax_;
        mcux = (cw + 7) / 8;
        mcuy = (ch + 7) / 8;
    } else {
        mcux = (width_ + 8 * hmax_ - 1) / (8 * hmax_);
        mcuy = (height_ + 8 * vmax_ - 1) / (8 * vmax_);
    }
    int until_restart = restart_interval_;
    for (int my = 0; my < mcuy; ++my) {
        for (int mx = 0; mx < mcux; ++mx) {
            if (restart_interval_) {
                if (until_restart == 0) {
                    restart(data);
                    until_restart = restart_interval_;
                }
                --until_restart;
            }
            if (ns == 1) {
                decode_block(*scan[0], mx, my);
            } else {
                for (Component* c : scan)
                    for (int v = 0; v < c->v; ++v)
                        for (int h = 0; h < c->h; ++h) decode_block(*c, mx * c->h + h, my * c->v + v);
            }
        }
    }
    // Hinter den Entropiedaten: bis zum nächsten Marker, der kein RSTn ist.
    size_t p = pos_;
    while (p + 1 < data.size && !(data[p] == 0xFF && data[p + 1] != 0x00 && data[p + 1] != 0xFF &&
                                  !(data[p + 1] >= 0xD0 && data[p + 1] <= 0xD7)))
        ++p;
    return p;
}

void JpegDecoder::convert(std::vector<uint32_t>& out) const {
    out.resize(size_t(width_) * size_t(height_));
    if (comps_.size() == 1) {
        const Component& y = comps_[0];
        for (int r = 0; r < height_; ++r) {
            const uint8_t* src = y.plane.data() + size_t(r) * size_t(y.bw) * 8;
            uint32_t* dst = out.data() + size_t(r) * size_t(width_);
            for (int x = 0; x < width_; ++x) dst[x] = uint32_t(src[x]) * 0x010101u;
        }
        return;
    }
    const Component &cy = comps_[0], &cb = comps_[1], &cr = comps_[2];
    const int yhs = shift_of(hmax_ / cy.h), yvs = shift_of(vmax_ / cy.v);
    const int bhs = shift_of(hmax_ / cb.h), bvs = shift_of(vmax_ / cb.v);
    const int rhs = shift_of(hmax_ / cr.h), rvs = shift_of(vmax_ / cr.v);
    for (int r = 0; r < height_; ++r) {
        const uint8_t* py = cy.plane.data() + size_t(r >> yvs) * size_t(cy.bw) * 8;
        const uint8_t* pb = cb.plane.data() + size_t(r >> bvs) * size_t(cb.bw) * 8;
        const uint8_t* pr = cr.plane.data() + size_t(r >> rvs) * size_t(cr.bw) * 8;
        uint32_t* dst = out.data() + size_t(r) * size_t(width_);
        for (int x = 0; x < width_; ++x) {
            const int32_t y = py[x >> yhs];
            const uint8_t b = pb[x >> bhs], c = pr[x >> rhs];
            const int32_t red = y + kColor.cr_r[c];
            const int32_t green = y + ((kColor.cb_g[b] + kColor.cr_g[c]) >> 16);
            const int32_t blue = y + kColor.cb_b[b];
            dst[x] = (uint32_t(clamp8(red)) << 16) | (uint32_t(clamp8(green)) << 8) | clamp8(blue);
        }
    }
}

void JpegDecoder::decode(ByteView data, std::vector<uint32_t>& out) {
    if (data.size < 4 || data[0] != 0xFF || data[1] != 0xD8) throw std::runtime_error("JPEG: SOI fehlt");
    frame_ = false;
    restart_interval_ = 0;
    bool scanned = false;
    size_t p = 2;
    for (;;) {
        // Marker: 0xFF, beliebig viele Füll-0xFF, dann der Code (B.1.1.2)
        if (p + 1 >= data.size) break;
        if (data[p] != 0xFF) throw std::runtime_error("JPEG: Marker erwartet");
        while (p < data.size && data[p] == 0xFF) ++p;
        if (p >= data.size) break;
        const uint8_t m = data[p++];
        if (m == 0xD9) break;                  // EOI
        if (m >= 0xD0 && m <= 0xD7) continue;  // verirrtes RSTn
        if (m == 0x01) continue;               // TEM
        const size_t len = be16(data, p);
        if (len < 2 || p + len > data.size) throw std::runtime_error("JPEG: Segment über das Bildende");
        ByteView seg = data.sub(p + 2, len - 2);
        switch (m) {
            case 0xC0:
            case 0xC1:
                read_sof(seg);
                break;
            case 0xC4:
                read_dht(seg);
                break;
            case 0xDB:
                read_dqt(seg);
                break;
            case 0xDD:
                restart_interval_ = be16(seg, 0);
                break;
            case 0xDA:
                p = read_sos(data, p + 2, len - 2);
                scanned = true;
                continue;
            default:
                if ((m >= 0xC2 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC))
                    throw std::runtime_error("JPEG: nur Baseline (Marker " + std::to_string(m) + ")");
                break;  // APPn, COM, DAC/DHP/EXP ohne Bedeutung hier
        }
        p += len;
    }
    if (!scanned) throw std::runtime_error("JPEG: kein Scan");
    convert(out);
}

}  // namespace silver
