#include "platform/present_gdi_win32.h"

#include "gfx/surface.h"
#include "gfx/viewport.h"

namespace silver {
namespace {

// The panel of the performance display, composed off screen (the picture under it, then the panel) and copied in one
// go: the window never shows the place without the panel, so it does not flicker. picture draws the window into a DC.
template <class Picture>
void present_panel(HDC dc, const re::perf::Image& panel, const Picture& picture) {
    const int w = panel.width * panel.scale, h = panel.height * panel.scale;
    BITMAPINFO bi = {};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
    void* bits = nullptr;
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (mem && bmp) {
        HGDIOBJ old = SelectObject(mem, bmp);
        SetViewportOrgEx(mem, -panel.x, -panel.y, nullptr);
        picture(mem);
        GdiFlush();
        re::perf::Image at_origin = panel;
        at_origin.x = at_origin.y = 0;
        re::perf::blend(at_origin, static_cast<uint32_t*>(bits), w, h, w);
        SetViewportOrgEx(mem, 0, 0, nullptr);
        BitBlt(dc, panel.x, panel.y, w, h, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
    }
    if (bmp) DeleteObject(bmp);
    if (mem) DeleteDC(mem);
}

}  // namespace

void present_surface(HDC dc, int dst_w, int dst_h, const Surface& s, bool integer, bool blur,
                     std::vector<uint32_t>& scratch, const re::perf::Image* overlay) {
    if (overlay) {
        present_panel(dc, *overlay, [&](HDC to) { present_surface(to, dst_w, dst_h, s, integer, blur, scratch); });
        SaveDC(dc);
        ExcludeClipRect(dc, overlay->x, overlay->y, overlay->x + overlay->width * overlay->scale,
                        overlay->y + overlay->height * overlay->scale);
    }
    const ViewRect r = fit_view(s.width(), s.height(), dst_w, dst_h, integer);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(dc, COLORONCOLOR);
    if (r.x > 0 || r.y > 0 || r.x + r.w < dst_w || r.y + r.h < dst_h) {
        // Borders without flicker: leave out the rectangle of the picture, draw the borders, then the picture.
        SaveDC(dc);
        ExcludeClipRect(dc, r.x, r.y, r.x + r.w, r.y + r.h);
        if (blur) {
            // Computed at a quarter of the resolution and stretched: it is blurred anyway.
            const int bw = (dst_w + 3) / 4, bh = (dst_h + 3) / 4;
            make_backdrop(s.pixels(), s.width(), s.height(), bw, bh, scratch);
            bi.bmiHeader.biWidth = bw;
            bi.bmiHeader.biHeight = -bh;  // top to bottom
            StretchDIBits(dc, 0, 0, dst_w, dst_h, 0, 0, bw, bh, scratch.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
        } else {
            const RECT all = {0, 0, dst_w, dst_h};
            FillRect(dc, &all, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        }
        RestoreDC(dc, -1);
    }
    bi.bmiHeader.biWidth = s.width();
    bi.bmiHeader.biHeight = -s.height();
    StretchDIBits(dc, r.x, r.y, r.w, r.h, 0, 0, s.width(), s.height(), s.pixels(), &bi, DIB_RGB_COLORS, SRCCOPY);
    if (overlay) RestoreDC(dc, -1);
}

}  // namespace silver
