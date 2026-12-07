#include "assets/credits_script.h"

#include <cstdint>
#include <stdexcept>

namespace silver {
namespace {

constexpr uint32_t kWordsPerOp[6] = {1, 1, 2, 2, 2, 0};
constexpr size_t kPictureTable = 0x18, kProgram = 0x138, kPictureEntry = 28;
constexpr size_t kMaxPictures = (kProgram - kPictureTable) / kPictureEntry - 1;
constexpr size_t kMaxOps = 4096, kMaxText = 128;

struct Section {
    uint32_t address = 0;  // Ladeadresse
    ByteView data;         // Inhalt in der Datei
};

std::vector<Section> pe_sections(ByteView exe) {
    if (exe.read<uint16_t>(0) != 0x5a4d) throw std::runtime_error("keine EXE");
    const uint32_t pe = exe.read<uint32_t>(0x3c);
    if (exe.read<uint32_t>(pe) != 0x00004550) throw std::runtime_error("keine PE-Datei");
    const uint16_t count = exe.read<uint16_t>(size_t(pe) + 6);
    const uint16_t optional = exe.read<uint16_t>(size_t(pe) + 20);
    if (exe.read<uint16_t>(size_t(pe) + 24) != 0x10b) throw std::runtime_error("keine 32-Bit-PE-Datei");
    const uint32_t base = exe.read<uint32_t>(size_t(pe) + 52);
    std::vector<Section> out;
    for (size_t i = 0; i < count; ++i) {
        const size_t h = size_t(pe) + 24 + optional + 40 * i;
        const uint32_t address = exe.read<uint32_t>(h + 12), size = exe.read<uint32_t>(h + 16);
        const uint32_t offset = exe.read<uint32_t>(h + 20);
        out.push_back({base + address, exe.sub(offset, size)});
    }
    return out;
}

std::string string_at(const std::vector<Section>& sections, uint32_t address) {
    for (const Section& s : sections) {
        if (address < s.address || address - s.address >= s.data.size) continue;
        std::string text;
        for (size_t i = address - s.address; text.size() < kMaxText; ++i) {
            const uint8_t c = s.data[i];  // wirft hinter dem Abschnittsende
            if (c == 0) return text;
            text += char(c);
        }
        break;
    }
    throw std::runtime_error("Zeiger auf keine Zeichenkette");
}

CreditsScript read_tables(const std::vector<Section>& sections, ByteView at) {
    CreditsScript out;
    for (size_t i = 0;; ++i) {
        const size_t e = kPictureTable + i * kPictureEntry;
        const uint32_t name = at.read<uint32_t>(e);
        if (name == 0) break;
        if (i >= kMaxPictures) throw std::runtime_error("Bildtabelle ohne Ende");
        CreditsPicture p;
        p.file = string_at(sections, name);
        p.x = at.read<int32_t>(e + 4);
        p.y = at.read<int32_t>(e + 8);
        // Nur schlichte Dateinamen: der Name wird an einen Pfad gehängt.
        if (p.file.empty() || p.file.find_first_of("\\/.:") != std::string::npos || p.x < 0 || p.x >= 640 || p.y < 0 ||
            p.y >= 480)
            throw std::runtime_error("Eintrag der Bildtabelle passt nicht");
        out.pictures.push_back(p);
    }
    if (out.pictures.empty()) throw std::runtime_error("Bildtabelle leer");

    ByteReader r(at, kProgram);
    while (out.ops.size() < kMaxOps) {
        const uint32_t word = r.u32();
        CreditsOp op;
        if (word > 5) {
            op.kind = CreditsOp::Kind::Text;
            op.text = string_at(sections, word);
        } else {
            op.kind = CreditsOp::Kind(word);
            if (kWordsPerOp[word] == 2) op.arg = r.i32();
        }
        if (op.kind == CreditsOp::Kind::Picture && (op.arg < -1 || op.arg >= int(out.pictures.size())))
            throw std::runtime_error("Bildnummer im Programm passt nicht");
        if (op.kind == CreditsOp::Kind::Colour && (op.arg < 0 || op.arg > 255))
            throw std::runtime_error("Farbe im Programm passt nicht");
        out.ops.push_back(op);
        if (op.kind == CreditsOp::Kind::End) return out;
    }
    throw std::runtime_error("Programm ohne Ende");
}

}  // namespace

CreditsScript parse_exe_credits(ByteView exe) {
    const std::vector<Section> sections = pe_sections(exe);
    for (const Section& s : sections) {
        for (size_t at = 0; at + sizeof(kWordsPerOp) <= s.data.size; at += 4) {
            if (std::memcmp(s.data.data + at, kWordsPerOp, sizeof(kWordsPerOp)) != 0) continue;
            try {
                return read_tables(sections, s.data.from(at));
            } catch (const std::exception&) {
                continue;  // dieselbe Wortfolge an anderer Stelle: weitersuchen
            }
        }
    }
    throw std::runtime_error("Abspann-Tabellen nicht gefunden");
}

CreditsScript pictures_only_credits() {
    CreditsScript out;
    out.pictures = {{"david", 0, 0},     {"jug", 0, 171},    {"jennifer", 200, 0}, {"draco", 0, 0},  {"fuge", 160, 148},
                    {"silver", 100, 10}, {"vivienne", 0, 0}, {"tarasque", 136, 0}, {"silver2", 0, 0}};
    auto add = [&](CreditsOp::Kind kind, int arg, int count) {
        CreditsOp op;
        op.kind = kind;
        op.arg = arg;
        for (int i = 0; i < count; ++i) out.ops.push_back(op);
    };
    add(CreditsOp::Kind::NewLine, 0, 16);
    for (int i = 0; i < int(out.pictures.size()); ++i) {
        add(CreditsOp::Kind::Picture, i, 1);
        add(CreditsOp::Kind::NewLine, 0, 14);
    }
    add(CreditsOp::Kind::Picture, -1, 1);
    add(CreditsOp::Kind::NewLine, 0, 4);
    add(CreditsOp::Kind::End, 0, 1);
    return out;
}

}  // namespace silver
