// Box with the text beside the figure that speaks (silver.exe 0x4a2110, 0x4a2350, 0x4a2430).
// Filter: silver_test.exe <game> ui_dialog_box
#include <optional>
#include <string>

#include "assets/game_data.h"
#include "check.h"
#include "drawn_bounds.h"
#include "gfx/surface.h"
#include "ui/dialog_box.h"
#include "ui/ui_assets.h"

using namespace silver;
using namespace silver::ui;
using silver::test::check;
using silver::test::drawn_bounds;

namespace {

DialogPanel start(const UiAssets& assets, const std::optional<SpeakerAnchor>& speaker, char prompt = 0,
                  const std::optional<SpeakerLook>& look = std::nullopt) {
    DialogStep step;
    step.speaker = "GRANDAD";
    step.text = "Test";
    step.color = TextColor::Red;
    step.prompt = prompt;
    step.look = look;
    DialogScript script;
    script.steps.push_back(step);
    DialogPanel panel(assets);
    panel.start(script, speaker);
    return panel;
}

Surface drawn(const DialogPanel& panel) {
    Surface s(640, 480);
    s.clear(0);
    panel.draw(s);
    return s;
}

std::string text(const Rect& r) {
    return std::to_string(r.x) + "," + std::to_string(r.y) + " " + std::to_string(r.w) + "x" + std::to_string(r.h);
}

// Pixels of another colour than fill where a portrait could be.
int covered(const Surface& s, int x, int y, uint32_t fill) {
    int n = 0;
    for (int row = y; row < y + 60; ++row)
        for (int col = x; col < x + 44; ++col) n += s.pixels()[row * 640 + col] != fill;
    return n;
}

}  // namespace

SILVER_TEST_DATA(ui_dialog_box_at_speaker) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    const auto box = [&](const SpeakerAnchor& speaker) { return start(assets, speaker).box(); };

    const Rect middle = box({320, 250, 400});
    check(middle.w == 515 && middle.x == 320 - 515 / 2 && middle.bottom() == 250 - 12,
          "in the middle: centred above the head, " + text(middle));
    check(box({40, 250, 400}).x == 8 && box({600, 250, 400}).right() == 632, "left and right: 8 pixels off the edge");
    const Rect below = box({320, 90, 250});
    check(below.y == 250 + 12, "no room above: below the feet, " + text(below));
    const Rect high = box({320, 90, 460}), low = box({320, 70, 380});
    check(high.y == 68 && low.bottom() == 472,
          "no room at all: at the end with more room, " + text(high) + " and " + text(low));
    const Rect outro = box({320, 330, 400, true});
    check(outro.y >= 196 && outro.bottom() <= 344, "end sequence: between the black bars, " + text(outro));

    DialogPanel moved = start(assets, SpeakerAnchor{40, 250, 400});
    moved.move_box({320, 250, 400});
    check(moved.box().x == middle.x && moved.box().y == middle.y, "the camera rolls: the box goes along");
}

SILVER_TEST_DATA(ui_dialog_box_portrait_side) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    const DialogPanel at_left = start(assets, SpeakerAnchor{40, 250, 400});
    const DialogPanel at_right = start(assets, SpeakerAnchor{600, 250, 400});
    const Surface left = drawn(at_left), right = drawn(at_right);
    const Rect seen = drawn_bounds(left, 0, 480);
    const Rect &box = at_left.box(), &pushed = at_right.box();
    check(seen.x == box.x && seen.y == box.y && seen.w == box.w && seen.h == box.h,
          "no portrait at the top right, all inside the box, " + text(seen));

    const uint32_t fill = assets.palette().color(21);
    const int y = box.y + 14, from_left = 10, from_right = 34 + 22;
    check(covered(left, box.x + from_left, y, fill) > 2000 && covered(left, box.right() - from_right, y, fill) == 0,
          "portrait on the left, red fill");
    check(covered(right, pushed.x + from_left, y, fill) < 1500 &&
              covered(right, pushed.right() - from_right, y, fill) > 2000,
          "right edge: portrait on the right");
}

SILVER_TEST_DATA(ui_dialog_box_answers) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    for (const int x : {40, 600}) {
        DialogPanel p = start(assets, SpeakerAnchor{x, 250, 400}, '?');
        p.advance();
        const Rect yes = p.yes_rect(), no = p.no_rect();
        const int limit = x == 600 ? p.box().right() - 60 : p.box().right();  // the portrait is on the right there
        check(p.asking() && no.x > p.box().x && no.right() <= yes.x && yes.right() <= limit &&
                  yes.bottom() <= p.box().bottom(),
              "answers inside the box: " + text(no) + ", " + text(yes));
        UiInput in;
        in.left_pressed = true, in.mouse_x = yes.x + 5, in.mouse_y = yes.y + 5;
        const DialogAction a = p.update(in);
        check(a.kind == DialogAction::Answer && a.yes, "click on the tick: yes");
    }
}

SILVER_TEST_DATA(ui_dialog_box_without_speaker) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    const DialogPanel nobody = start(assets, std::nullopt);
    const Rect& box = nobody.box();
    check(box.x == 20 && box.y == 340 && box.w == 600 && box.h == 128, "field at the bottom");
    check(drawn_bounds(drawn(nobody), 0, 100).x >= 570, "portrait at the top right");
}

// Function 265 (silver.exe 0x4ca4a0): the given name stands below the portrait, an empty one leaves the place free.
SILVER_TEST_DATA(ui_dialog_box_given_name) {
    const GameData data(game_dir);
    const UiAssets assets(data);
    const std::optional<SpeakerAnchor> at = SpeakerAnchor{320, 250, 400};
    const auto differing = [](const Surface& a, const Surface& b, const Rect& r) {
        int n = 0;
        for (int y = r.y; y < r.bottom(); ++y)
            for (int x = r.x; x < r.right(); ++x) n += a.pixels()[y * 640 + x] != b.pixels()[y * 640 + x];
        return n;
    };
    const Rect box = start(assets, at).box();
    const Rect face{box.x + 10, box.y + 14, 44, 60}, name{box.x + 6, box.y + 86, 52, 16};
    const Surface plain = drawn(start(assets, at));
    const Surface george = drawn(start(assets, at, 0, SpeakerLook{"George", -1}));
    const Surface flo = drawn(start(assets, at, 0, SpeakerLook{"Flo", 40}));
    const Surface nameless = drawn(start(assets, at, 0, SpeakerLook{}));
    check(differing(plain, george, face) == 0 && differing(plain, george, name) > 0, "another name, the same face");
    check(differing(plain, flo, face) > 500 && differing(george, flo, name) > 0, "another name and another face");
    int letters = 0;
    for (int y = name.y; y < name.bottom(); ++y)
        for (int x = name.x; x < name.right(); ++x)
            letters += nameless.pixels()[y * 640 + x] != nameless.pixels()[name.y * 640 + name.x];
    check(letters == 0 && differing(plain, nameless, face) == 0, "no name: only the face");
}
