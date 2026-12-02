#pragma once
#include <cstdint>
#include <vector>

#include "core/bytes.h"

namespace silver {

// RNC ProPack (Rob Northen Computing), Methode 1: LZ77 mit drei Huffman-Tabellen je Block.
// Silver packt damit die Raumarchive (*.pak, Kopf "RNC\x01", belegt an allen 308 PAK der GOG-Fassung).
// Formatwissen aus dernc von Jon Skeet (in silvie enthalten, nur gelesen) und der Beschreibung der
// ProPack-Methode 1; der Code hier ist eigenständig geschrieben.
//
// Kopf (18 Byte, big-endian): "RNC", Methode, ungepackte Größe u32, gepackte Größe u32,
// CRC der ungepackten Daten u16, CRC der gepackten Daten u16, Leeway u8, Blockzahl u8.
struct RncHeader {
    uint8_t method = 0;
    uint32_t unpacked_size = 0;
    uint32_t packed_size = 0;
    uint16_t unpacked_crc = 0;
    uint16_t packed_crc = 0;
};

constexpr size_t kRncHeaderSize = 18;

bool is_rnc(ByteView data);
RncHeader read_rnc_header(ByteView data);

// Entpackt und prüft beide Prüfsummen. Wirft std::runtime_error bei Formatfehlern.
std::vector<uint8_t> rnc_unpack(ByteView data);

// CRC-16 wie bei RNC: Polynom 0xA001 (gespiegelt), Startwert 0.
uint16_t rnc_crc(const uint8_t* data, size_t size);

}  // namespace silver
