#include "ui/speaker_box.h"

#include <algorithm>

namespace silver::ui {

SpeakerBox place_speaker_box(const SpeakerAnchor& speaker, int width, int height) {
    constexpr int kEdge = 8, kGap = 12, kWindow = 640;
    const int first = speaker.outro ? 196 : 68, last = speaker.outro ? 344 : 472;

    SpeakerBox out;
    const int left = std::max(kEdge, speaker.x - width / 2), right_most = kWindow - kEdge - width;
    out.portrait_right = left > right_most;
    out.box = {std::min(left, right_most), first, width, height};

    const int above = std::max(first + 1, std::clamp(speaker.top, first, last) - kGap);
    const int below = std::min(last - 1, std::clamp(speaker.bottom, first, last) + kGap);
    if (above - first >= height)
        out.box.y = above - height;
    else if (last - below >= height)
        out.box.y = below;
    else if (above - first <= last - below)
        out.box.y = last - height;
    return out;
}

}  // namespace silver::ui
