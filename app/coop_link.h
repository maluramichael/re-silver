#pragma once
#include "coop/sound_tap.h"

namespace silver {
class Surface;
namespace coop {
class Guest;
class Host;
}  // namespace coop
namespace game {
class AudioSink;
class GameSession;
}  // namespace game
namespace ui {
class UiAssets;
}
}  // namespace silver

namespace silver {

// What ties the session of one GameView to the other players of a co-op game (docs/coop.md): this side plays for the
// guests of a host, or it shows what the host plays. Without either nothing happens here.
class CoopLink {
public:
    enum class Shown { Nothing, SameGame, NewGame };

    explicit CoopLink(game::AudioSink* out) : sounds_(out) {}
    // One of them or none. They have to outlive the link or be taken away again.
    void connect(coop::Host* host, coop::Guest* guest);
    game::AudioSink& sounds() { return sounds_; }  // the session plays into it

    bool is_guest() const { return guest_ != nullptr; }
    bool has_guests() const;
    // The guests hear only what the logic plays, not the clicks of the host.
    void begin_ticks() { sounds_.record(has_guests()); }
    void end_ticks() { sounds_.record(false); }

    void order(game::GameSession& s) const;          // guest: what was submitted goes to the host
    void serve(game::GameSession& s, bool running);  // host: orders in, state and sounds out
    Shown show_host(game::GameSession& s);           // guest
    void draw(Surface& s, const ui::UiAssets& assets, const game::GameSession& session) const;  // why nothing moves

private:
    coop::Host* host_ = nullptr;
    coop::Guest* guest_ = nullptr;
    coop::SoundTap sounds_;
};

}  // namespace silver
