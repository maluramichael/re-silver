#pragma once
// Zugriff auf die inneren Teile von GameSession, GameApiImpl und DialogRunner (dort als friend eingetragen):
// Spielstände (game/savegame.cpp) und das Bild für Mitspieler (game/mirror.cpp).
#include <cstdint>
#include <memory>
#include <vector>

#include "core/bytes.h"

namespace silver {
class ScriptVm;
}

namespace silver::game {

class GameSession;
class DialogRunner;
class StateReader;
class StateWriter;
struct Room;

class SaveAccess {
public:
    // Mirror: any moment of a running game, only to be shown (game/mirror.h).
    enum class Purpose : uint8_t { SaveGame, Mirror };

    static std::vector<uint8_t> save(const GameSession& s, Purpose purpose);
    static void load(GameSession& s, ByteView state, Purpose purpose);
    static bool can_save(const GameSession& s);
    // Music and looped sounds of the state.
    static void start_loops(const GameSession& s);

    static std::vector<uint8_t> mirror(const GameSession& s);
    static void show(GameSession& s, ByteView state, int player);

private:
    struct SavedScript {
        bool loaded = false;
        std::vector<int32_t> data;
    };
    static void check_savable(const GameSession& s);
    static void fill_script_data(ScriptVm& vm, const std::vector<int32_t>& data);
    static std::unique_ptr<ScriptVm> load_vm(GameSession& s, const Room& room, const SavedScript& saved,
                                             Purpose purpose);
    static void write_dialog(StateWriter& w, const DialogRunner& d);
    static void read_dialog(StateReader& r, DialogRunner& d);
};

}  // namespace silver::game
