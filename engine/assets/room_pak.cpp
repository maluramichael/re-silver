#include "assets/room_pak.h"

#include <stdexcept>
#include <string>

#include "core/rnc.h"

namespace silver {

std::vector<ByteView> split_sections(ByteView data) {
    std::vector<ByteView> out;
    ByteReader r(data);
    while (r.remaining() > 0) {
        uint32_t n = r.u32();
        if (n > r.remaining()) throw std::runtime_error("PAK: Abschnitt " + std::to_string(out.size()) + " zu lang");
        out.push_back(data.sub(r.pos(), n));
        r.skip(n);
    }
    return out;
}

RoomPak parse_room_pak(ByteView file) {
    RoomPak pak;
    pak.unpacked = rnc_unpack(file);
    pak.sections = split_sections({pak.unpacked.data(), pak.unpacked.size()});
    if (pak.sections.size() != kRoomPakSections)
        throw std::runtime_error("PAK: " + std::to_string(pak.sections.size()) + " statt 7 Abschnitte");
    if (pak.sections[0].size != kRawHeaderSize) throw std::runtime_error("PAK: RAW-Kopf nicht 44 Byte");
    if (pak.sections[1].size != 768) throw std::runtime_error("PAK: Palette nicht 768 Byte");
    pak.background = make_raw(parse_raw_header(pak.sections[0]), pak.sections[1], pak.sections[2]);
    return pak;
}

}  // namespace silver
