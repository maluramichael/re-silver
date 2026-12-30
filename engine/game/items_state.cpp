#include "game/items_state.h"
#include "game/state_bytes.h"

#include <stdexcept>

namespace silver::game {

namespace {

void write_item(StateWriter& w, const ItemInstance& it) {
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

ItemInstance read_item(StateReader& r) {
    ItemInstance it;
    it.uid = r.i32();
    it.type = r.i32();
    it.count = r.i32();
    const uint8_t p = r.u8();
    if (p > uint8_t(ItemPlace::Gone)) throw std::runtime_error("ItemsState: unbekannter Ort");
    it.place = ItemPlace(p);
    it.owner = r.capped_str();
    it.actor = r.i32();
    it.room = r.capped_str();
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
    StateWriter w(out);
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
    StateReader r(in, "ItemsState");
    if (r.u32() != kMagic) throw std::runtime_error("ItemsState: keine Gegenstandsdaten");
    const uint32_t version = r.u32();
    if (version < 1 || version > kVersion)
        throw std::runtime_error("ItemsState: unbekannte Fassung " + std::to_string(version));
    ItemsState s;
    for (uint32_t i = 0, n = r.capped_count(); i < n; ++i) s.items.push_back(read_item(r));
    s.next_uid = r.i32();
    s.gold = r.i32();
    for (uint32_t i = 0, n = r.capped_count(); i < n; ++i) {
        std::string k = r.capped_str();
        s.ammo[k] = r.i32();
    }
    for (uint32_t i = 0, n = r.capped_count(); i < n; ++i) s.unlocked.insert(r.capped_str());
    for (uint32_t i = 0, n = r.capped_count(); i < n; ++i) s.taken.insert(r.capped_str());
    for (uint32_t i = 0, n = r.capped_count(); i < n; ++i) {
        std::string k = r.capped_str();
        s.active[k] = r.i32();
    }
    for (uint32_t i = 0, n = r.capped_count(); i < n; ++i) {
        PotionEffect e;
        e.hero = r.capped_str();
        e.type = r.i32();
        e.until_tick = r.i64();
        s.effects.push_back(e);
    }
    s.picked_up = r.i32();
    s.picked_up_until = r.i64();
    for (uint32_t i = 0, n = version >= 2 ? r.capped_count() : 0; i < n; ++i) {
        std::vector<int32_t>& kept = s.stored[r.i32()];
        for (uint32_t k = 0, m = r.capped_count(); k < m; ++k) kept.push_back(r.i32());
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
