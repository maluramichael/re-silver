#pragma once
#include "ui/ui_input.h"

namespace silver::ui {

// Figure that speaks, in window pixels (640x480): the middle of the figure, its head and its feet.
struct SpeakerAnchor {
    int x = 0;
    int top = 0;
    int bottom = 0;
    bool outro = false;  // the end sequence keeps the box between its black bars
};

struct SpeakerBox {
    Rect box;
    bool portrait_right = false;
};

// Place of the text box beside the figure that speaks (silver.exe 0x4a2110): centred on it, 8 pixels off the left and
// right edge, 12 pixels above the head, else 12 below the feet, else at the end of the picture with more room. A box
// that the right edge pushes back has its portrait on the right.
SpeakerBox place_speaker_box(const SpeakerAnchor& speaker, int width, int height);

}  // namespace silver::ui
