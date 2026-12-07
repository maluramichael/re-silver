#include "game/items_state.h"

#include <cstring>
#include <stdexcept>

namespace silver::game {

namespace {

class Writer {
public:
    explicit Writer(std::vector<uint8_t>& o) : o_(o) {}
    void u8(uint8_t v) { o_.push_back(v); }
    void i32(int32_t v) {
        uint8_t b[4];
        std::memcpy(b, &v, 4);
        o_.insert(o_.end(), b, b + 4);
    }
    void u32(uint32_t v) { i32(int32_t(v)); }
    void i64(int64_t v) {
        i32(int32_t(uint64_t(v) & 0xffffffffu));
        i32(int32_t(uint64_t(v) >> 32));
    }
    void f32(float v) {
        int32_t i;
        std::memcpy(&i, &v, 4);
        i32(i);
    }
    void str(const std::string& s) {
        u32(uint32_t(s.size()));
        o_.insert(o_.end(), s.begin(), s.end());
    }

private:
    std::vector<uint8_t>& o_;
};

class Reader {
public:
    explicit Reader(ByteView v) : r_(v) {}
    uint8_t u8() { return r_.u8(); }
    int32_t i32() { return r_.i32(); }
    uint32_t u32() { return r_.u32(); }
    int64_t i64() {
        const uint64_t lo = uint32_t(r_.i32()), hi = uint32_t(r_.i32());
        return int64_t(lo | (hi << 32));
    }
    float f32() {
        const int32_t i = r_.i32();
        float v;
        std::memcpy(&v, &i, 4);
        return v;
    }
    std::string str() {
        const uint32_t n = r_.u32();
        if (n > (1u << 20)) throw std::runtime_error("ItemsState: Zeichenkette zu lang");
        return r_.chars(n);
    }
    uint32_t count() {
        const uint32_t n = r_.u32();
        if (n > (1u << 20)) throw std::runtime_error("ItemsState: Anzahl zu groß");
        return n;
    }

private:
    ByteReader r_;
};

void write_item(Writer& w, const ItemInstance& it) {
    w.i32(it.uid);
    w.i32(it.type);
    w.i32(it.count);
    w.u8(uint8_t(it.place));
    w.str(it.owner);
    w.i32(it.actor);
    w.str(it.room);
    w.f32(it.pos.x);
    w.f32(it.pos.y);
    w.f32(it.pos.z);
    w.u8(it.equipped ? 1 : 0);
    w.u8(it.keep ? 1 : 0);
    w.i32(it.charge);
    w.i32(it.level);
    w.i32(it.uses);
    w.i32(it.strength);
    w.i32(it.flags);
}

ItemInstance read_item(Reader& r) {
    ItemInstance it;
    it.uid = r.i32();
    it.type = r.i32();
    it.count = r.i32();
    const uint8_t p = r.u8();
    if (p > uint8_t(ItemPlace::Gone)) throw std::runtime_error("ItemsState: unbekannter Ort");
    it.place = ItemPlace(p);
    it.owner = r.str();
    it.actor = r.i32();
    it.room = r.str();
    it.pos.x = r.f32();
    it.pos.y = r.f32();
    it.pos.z = r.f32();
    it.equipped = r.u8() != 0;
    it.keep = r.u8() != 0;
    it.charge = r.i32();
    it.level = r.i32();
    it.uses = r.i32();
    it.strength = r.i32();
    it.flags = r.i32();
    return it;
}

}  // namespace

ItemInstance* ItemsState::find(int32_t uid) {
    for (ItemInstance& it : items)
        if (it.uid == uid) return &it;
    return nullptr;
}

const ItemInstance* ItemsState::find(int32_t uid) const {
    for (const ItemInstance& it : items)
        if (it.uid == uid) return &it;
    return nullptr;
}

void ItemsState::write(std::vector<uint8_t>& out) const {
    Writer w(out);
    w.u32(kMagic);
    w.u32(kVersion);
    w.u32(uint32_t(items.size()));
    for (const ItemInstance& it : items) write_item(w, it);
    w.i32(next_uid);
    w.i32(gold);
    w.u32(uint32_t(ammo.size()));
    for (const auto& kv : ammo) {
        w.str(kv.first);
        w.i32(kv.second);
    }
    w.u32(uint32_t(unlocked.size()));
    for (const std::string& s : unlocked) w.str(s);
    w.u32(uint32_t(taken.size()));
    for (const std::string& s : taken) w.str(s);
    w.u32(uint32_t(active.size()));
    for (const auto& kv : active) {
        w.str(kv.first);
        w.i32(kv.second);
    }
    w.u32(uint32_t(effects.size()));
    for (const PotionEffect& e : effects) {
        w.str(e.hero);
        w.i32(e.type);
        w.i64(e.until_tick);
    }
    w.i32(picked_up);
    w.i64(picked_up_until);
    w.u32(uint32_t(stored.size()));
    for (const auto& kv : stored) {
        w.i32(kv.first);
        w.u32(uint32_t(kv.second.size()));
        for (int32_t uid : kv.second) w.i32(uid);
    }
}

ItemsState ItemsState::read(ByteView in) {
    Reader r(in);
    if (r.u32() != kMagic) throw std::runtime_error("ItemsState: keine Gegenstandsdaten");
    const uint32_t version = r.u32();
    if (version < 1 || version > kVersion)
        throw std::runtime_error("ItemsState: unbekannte Fassung " + std::to_string(version));
    ItemsState s;
    for (uint32_t i = 0, n = r.count(); i < n; ++i) s.items.push_back(read_item(r));
    s.next_uid = r.i32();
    s.gold = r.i32();
    for (uint32_t i = 0, n = r.count(); i < n; ++i) {
        std::string k = r.str();
        s.ammo[k] = r.i32();
    }
    for (uint32_t i = 0, n = r.count(); i < n; ++i) s.unlocked.insert(r.str());
    for (uint32_t i = 0, n = r.count(); i < n; ++i) s.taken.insert(r.str());
    for (uint32_t i = 0, n = r.count(); i < n; ++i) {
        std::string k = r.str();
        s.active[k] = r.i32();
    }
    for (uint32_t i = 0, n = r.count(); i < n; ++i) {
        PotionEffect e;
        e.hero = r.str();
        e.type = r.i32();
        e.until_tick = r.i64();
        s.effects.push_back(e);
    }
    s.picked_up = r.i32();
    s.picked_up_until = r.i64();
    for (uint32_t i = 0, n = version >= 2 ? r.count() : 0; i < n; ++i) {
        std::vector<int32_t>& kept = s.stored[r.i32()];
        for (uint32_t k = 0, m = r.count(); k < m; ++k) kept.push_back(r.i32());
    }
    return s;
}

uint64_t ItemsState::hash() const {
    std::vector<uint8_t> b;
    write(b);
    uint64_t h = 1469598103934665603ull;
    for (uint8_t c : b) {
        h ^= c;
        h *= 1099511628211ull;
    }
    return h;
}

bool operator==(const ItemsState& a, const ItemsState& b) {
    std::vector<uint8_t> x, y;
    a.write(x);
    b.write(y);
    return x == y;
}

}  // namespace silver::game
