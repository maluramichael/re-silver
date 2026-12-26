#include "game/teleport.h"

#include <algorithm>
#include <cctype>

#include "assets/game_data.h"
#include "core/file.h"
#include "game/game_session.h"
#include "game/items_system.h"
#include "game/magic.h"
#include "gamedata/game_database.h"

namespace silver::game {

std::vector<TeleportArea> teleport_areas(const GameData& data, const LevelTable& levels) {
    std::vector<TeleportArea> out;
    for (const LevelZone& z : levels.zones) {
        TeleportArea area{z.folder, {}};
        for (const LevelRoom& r : z.rooms)
            if (file_exists(data.room_pak(z.folder + "/" + r.folder))) area.rooms.push_back(r.folder);
        // Folders with a room archive that the table does not name (rain/wizardry, gno/screen6a, ...), after its rooms.
        std::vector<std::string> extra;
        for (const DirEntry& e : list_directory(data.path("levels/" + z.folder))) {
            std::string folder = e.name;
            for (char& c : folder) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (e.is_directory && std::find(area.rooms.begin(), area.rooms.end(), folder) == area.rooms.end() &&
                !data.room_paks(z.folder + "/" + folder).empty())
                extra.push_back(folder);
        }
        std::sort(extra.begin(), extra.end());
        area.rooms.insert(area.rooms.end(), extra.begin(), extra.end());
        if (!area.rooms.empty()) out.push_back(std::move(area));
    }
    return out;
}

void give_everything(GameSession& session, ItemSystem& items) {
    const Actor* hero = session.primary_actor();
    if (!hero) return;
    const std::string key = ItemSystem::hero_key(*hero);
    constexpr int kPlenty = 100000;  // gold and ammunition stop at the maxima of ammo_list_p
    for (const ItemInfo& i : items.db().items) {
        const bool stock = i.id == ItemSystem::kGold || i.id == ItemSystem::kQuiver ||
                           i.id == ItemSystem::kFireQuiver ||
                           *ItemSystem::ammo_kind_of(i.id) != '\0' && i.kind == ItemKind::Thrown;
        if (stock)
            items.give(key, i.id, i.id == ItemSystem::kGold ? kPlenty : 10);
        else if (!items.party_has(session, i.id))
            items.give(key, i.id);
    }
    constexpr int kTopLevelUses = 60;  // -orb-level 3 (GameView::start)
    for (int orb = 0; orb < kOrbCount; ++orb) session.magic().give_orb(orb, kTopLevelUses);
}

}  // namespace silver::game
