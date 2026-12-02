#include "assets/dialog.h"

#include <stdexcept>

namespace silver {

void unxor_dialog(std::vector<uint8_t>& data) {
    static const uint8_t key[3] = {0x52, 0xa6, 0xfa};
    for (size_t i = 0; i < data.size(); ++i) data[i] ^= uint8_t(key[i % 3] - 4 * (i / 3));
}

Dialog parse_dialog(ByteView file) {
    std::vector<uint8_t> plain(file.begin(), file.end());
    unxor_dialog(plain);
    ByteReader r({plain.data(), plain.size()});
    Dialog d;
    uint32_t size = r.u32();
    uint32_t events = r.u32();
    uint32_t topics = r.u32();
    uint32_t replies = r.u32();
    if (size != plain.size()) throw std::runtime_error("ENG: Größenfeld passt nicht zur Datei");
    if (events > 100000 || topics > 100000 || replies > 100000) throw std::runtime_error("ENG: Zahlen unplausibel");
    for (int32_t& u : d.unknown) u = r.i32();

    d.events.resize(events);
    for (DialogEvent& e : d.events) {
        uint32_t n = r.u32();
        for (int32_t& u : e.unknown) u = r.i32();
        e.name = r.cstring();
        e.trigger = r.cstring();
        if (n > r.remaining()) throw std::runtime_error("ENG: Themenzahl unplausibel");
        e.topics.resize(n);
        for (std::string& t : e.topics) t = r.cstring();
    }
    d.topics.resize(topics);
    for (DialogTopic& t : d.topics) {
        uint32_t n = r.u32();
        for (int32_t& u : t.unknown) u = r.i32();
        t.name = r.cstring();
        if (n > r.remaining()) throw std::runtime_error("ENG: Antwortzahl unplausibel");
        t.replies.resize(n);
        for (std::string& s : t.replies) s = r.cstring();
    }
    d.replies.resize(replies);
    for (DialogReply& a : d.replies) {
        a.name = r.cstring();
        a.character = r.cstring();
        a.color = r.cstring();
        a.anim = r.cstring();
        a.text = r.cstring();
    }
    if (r.remaining() != 0) throw std::runtime_error("ENG: Daten hinter der letzten Antwort");
    return d;
}

}  // namespace silver
