#include "platform/present_d3d9_win32.h"

#include <d3d9.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace silver {
namespace {

template <class T>
void release(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

std::string hr_text(const char* what, HRESULT hr) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s 0x%08lX", what, static_cast<unsigned long>(hr));
    return buf;
}

struct Clip {
    bool visible = false;
    RECT src = {}, dst = {};
};

// Das Zielrechteck darf nicht über die Fläche ragen (ganzzahlig vergrößert werden Ränder abgeschnitten, x und y
// negativ): auf die Fläche kürzen und das Quellrechteck im selben Verhältnis mitnehmen. visible false: nichts zu
// zeigen.
Clip clip_to_window(const SIZE& image, const ViewRect& r, const SIZE& client) {
    Clip c;
    const int x0 = std::max(r.x, 0), y0 = std::max(r.y, 0);
    const int x1 = std::min(r.x + r.w, static_cast<int>(client.cx));
    const int y1 = std::min(r.y + r.h, static_cast<int>(client.cy));
    if (x1 <= x0 || y1 <= y0) return c;
    const auto map = [](int v, int origin, int span, LONG size) {
        return static_cast<LONG>(static_cast<long long>(v - origin) * size / span);
    };
    c.visible = true;
    c.dst = {x0, y0, x1, y1};
    c.src = {map(x0, r.x, r.w, image.cx), map(y0, r.y, r.h, image.cy), map(x1, r.x, r.w, image.cx),
             map(y1, r.y, r.h, image.cy)};
    return c;
}

}  // namespace

struct D3d9Presenter::Impl {
    HMODULE dll = nullptr;
    IDirect3D9* d3d = nullptr;
    IDirect3DDevice9* dev = nullptr;
    HWND hwnd = nullptr;
    D3DPRESENT_PARAMETERS pp = {};
    IDirect3DSurface9* upload = nullptr;  // Systemspeicher, Größe des Quellbilds
    IDirect3DSurface9* gpu = nullptr;     // Grafikspeicher, gleiche Größe: UpdateSurface-Ziel, dann StretchRect
    int src_w = 0, src_h = 0;
    UINT max_w = 0, max_h = 0;
    bool linear_ok = false;
    bool failed = false;
    std::string error, adapter;

    Impl() = default;
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    Impl(Impl&&) = delete;
    Impl& operator=(Impl&&) = delete;
    ~Impl() {
        drop_surfaces();
        release(dev);
        release(d3d);
        if (dll) FreeLibrary(dll);
    }

    void drop_surfaces() {
        release(upload);
        release(gpu);
        src_w = src_h = 0;
    }

    void fail(const std::string& why) {
        failed = true;
        error = why;
    }

    // Reset (Größe geändert oder Gerät zurück nach Verlust): die Flächen im Grafikspeicher müssen vorher weg.
    bool reset() {
        drop_surfaces();
        const HRESULT hr = dev->Reset(&pp);
        if (FAILED(hr) && hr != D3DERR_DEVICELOST && hr != D3DERR_DEVICENOTRESET) fail(hr_text("Reset", hr));
        return SUCCEEDED(hr);
    }

    // Bildschirm gesperrt, Moduswechsel (Alt+Enter), Alt+Tab: das Gerät ist erst verloren und will dann ein Reset.
    bool usable() {
        const HRESULT hr = dev->TestCooperativeLevel();
        if (hr == D3D_OK) return true;
        if (hr == D3DERR_DEVICENOTRESET) return reset();
        return false;  // D3DERR_DEVICELOST: warten
    }

    // Quellbild in die Fläche im Grafikspeicher bringen (Systemspeicher beschreiben, dann UpdateSurface).
    bool upload_image(const Surface& s) {
        D3DLOCKED_RECT lr = {};
        if (!ok(upload->LockRect(&lr, nullptr, 0), "LockRect")) return false;
        const size_t row = static_cast<size_t>(s.width()) * 4;
        for (int y = 0; y < s.height(); ++y)
            std::memcpy(static_cast<char*>(lr.pBits) + static_cast<size_t>(y) * static_cast<size_t>(lr.Pitch),
                        s.pixels() + static_cast<size_t>(y) * static_cast<size_t>(s.width()), row);
        upload->UnlockRect();
        return ok(dev->UpdateSurface(upload, nullptr, gpu, nullptr), "UpdateSurface");
    }

    // Nach bestandenem TestCooperativeLevel ist jeder Fehler außer DEVICELOST endgültig (zu wenig Grafikspeicher,
    // StretchRect nicht möglich ...): sonst bliebe das Fenster eingefroren, statt auf GDI zu wechseln.
    bool ok(HRESULT hr, const char* what) {
        if (SUCCEEDED(hr)) return true;
        if (hr != D3DERR_DEVICELOST) fail(hr_text(what, hr));
        return false;
    }

    bool ensure_backbuffer(int w, int h) {
        if (static_cast<int>(pp.BackBufferWidth) == w && static_cast<int>(pp.BackBufferHeight) == h) return true;
        pp.BackBufferWidth = static_cast<UINT>(w);
        pp.BackBufferHeight = static_cast<UINT>(h);
        return reset();
    }

    bool ensure_source(int w, int h) {
        if (gpu && src_w == w && src_h == h) return true;
        drop_surfaces();
        if (static_cast<UINT>(w) > max_w || static_cast<UINT>(h) > max_h) {
            fail("Bild " + std::to_string(w) + "x" + std::to_string(h) + " ist größer als die Grafikkarte erlaubt (" +
                 std::to_string(max_w) + "x" + std::to_string(max_h) + ")");
            return false;
        }
        const UINT uw = static_cast<UINT>(w), uh = static_cast<UINT>(h);
        if (!ok(dev->CreateOffscreenPlainSurface(uw, uh, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &upload, nullptr),
                "Systemspeicherfläche") ||
            !ok(dev->CreateOffscreenPlainSurface(uw, uh, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &gpu, nullptr),
                "Fläche im Grafikspeicher")) {
            drop_surfaces();
            return false;
        }
        src_w = w;
        src_h = h;
        return true;
    }
};

D3d9Presenter::D3d9Presenter() : d_(std::make_unique<Impl>()) {}
D3d9Presenter::~D3d9Presenter() = default;

std::unique_ptr<D3d9Presenter> D3d9Presenter::create(HWND hwnd, std::string& error) {
    std::unique_ptr<D3d9Presenter> p(new D3d9Presenter());
    Impl& d = *p->d_;
    d.dll = LoadLibraryA("d3d9.dll");
    if (!d.dll) {
        error = "d3d9.dll fehlt (DirectX 9 nicht installiert)";
        return nullptr;
    }
    using CreateFn = IDirect3D9*(WINAPI*)(UINT);
    // NOLINTNEXTLINE(bugprone-casting-through-void): FARPROC auf die echte Signatur, direkt warnt MSVC.
    const auto create = reinterpret_cast<CreateFn>(reinterpret_cast<void*>(GetProcAddress(d.dll, "Direct3DCreate9")));
    d.d3d = create ? create(D3D_SDK_VERSION) : nullptr;
    if (!d.d3d) {
        error = "Direct3DCreate9 liefert nichts";
        return nullptr;
    }
    d.hwnd = hwnd;
    RECT rc = {};
    GetClientRect(hwnd, &rc);
    d.pp.Windowed = TRUE;
    d.pp.SwapEffect = D3DSWAPEFFECT_COPY;    // der Inhalt bleibt nach Present stehen: read_back liest ihn
    d.pp.BackBufferFormat = D3DFMT_UNKNOWN;  // Format des Desktops
    d.pp.BackBufferCount = 1;
    d.pp.BackBufferWidth = static_cast<UINT>(rc.right > 0 ? rc.right : 16);
    d.pp.BackBufferHeight = static_cast<UINT>(rc.bottom > 0 ? rc.bottom : 16);
    d.pp.hDeviceWindow = hwnd;
    // Ohne Warten auf den Bildwechsel: der Takt des Spiels bleibt wie bei GDI (kein Tearing-Schutz, bewusst).
    d.pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
    // D3DCREATE_FPU_PRESERVE: Direct3D stellt sonst die FPU auf einfache Genauigkeit um, und die Spielrechnung
    // (Würfel, Wege) in double würde sich ändern.
    const DWORD flags = D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE;
    const HRESULT hr = d.d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, hwnd, flags, &d.pp, &d.dev);
    if (FAILED(hr)) {
        error = hr_text("kein Direct3D-9-Gerät", hr);
        return nullptr;
    }
    D3DADAPTER_IDENTIFIER9 id = {};
    if (SUCCEEDED(d.d3d->GetAdapterIdentifier(D3DADAPTER_DEFAULT, 0, &id))) d.adapter = id.Description;
    D3DCAPS9 caps = {};
    if (FAILED(d.dev->GetDeviceCaps(&caps))) {
        error = "GetDeviceCaps scheitert";
        return nullptr;
    }
    d.max_w = caps.MaxTextureWidth;
    d.max_h = caps.MaxTextureHeight;
    d.linear_ok = (caps.StretchRectFilterCaps & D3DPTFILTERCAPS_MINFLINEAR) != 0 &&
                  (caps.StretchRectFilterCaps & D3DPTFILTERCAPS_MAGFLINEAR) != 0;
    // Nur 32 Bit je Pixel: das Quellbild ist X8R8G8B8, StretchRect und read_back setzen es auch für das Ziel voraus.
    IDirect3DSurface9* back = nullptr;
    D3DSURFACE_DESC desc = {};
    if (SUCCEEDED(d.dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back))) {
        back->GetDesc(&desc);
        back->Release();
    }
    if (desc.Format != D3DFMT_X8R8G8B8) {
        error = "Direct3D 9 braucht einen 32-Bit-Desktop";
        return nullptr;
    }
    return p;
}

bool D3d9Presenter::failed() const {
    return d_->failed;
}
const std::string& D3d9Presenter::error() const {
    return d_->error;
}
const std::string& D3d9Presenter::adapter() const {
    return d_->adapter;
}

bool D3d9Presenter::present(const Surface& s, const ViewRect& r, const SIZE& client, bool smooth) {
    Impl& d = *d_;
    const int client_w = static_cast<int>(client.cx), client_h = static_cast<int>(client.cy);
    if (d.failed || client_w <= 0 || client_h <= 0 || r.w <= 0 || r.h <= 0) return false;
    if (!d.usable() || !d.ensure_backbuffer(client_w, client_h) || !d.ensure_source(s.width(), s.height()))
        return false;
    if (!d.upload_image(s)) return false;
    IDirect3DSurface9* back = nullptr;
    if (!d.ok(d.dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back), "GetBackBuffer")) return false;
    const SIZE image = {s.width(), s.height()};
    const Clip clip = clip_to_window(image, r, client);
    HRESULT st = D3D_OK;  // leeres Ziel (Fenster zu klein): nichts zu zeigen, kein Fehler
    if (clip.visible) {
        const RECT& dst = clip.dst;
        if (dst.left > 0 || dst.top > 0 || dst.right < client_w || dst.bottom < client_h)
            d.dev->ColorFill(back, nullptr, D3DCOLOR_XRGB(0, 0, 0));
        st = d.dev->StretchRect(d.gpu, &clip.src, back, &dst, smooth && d.linear_ok ? D3DTEXF_LINEAR : D3DTEXF_POINT);
    }
    back->Release();
    if (!d.ok(st, "StretchRect")) return false;
    // Present scheitert mit D3DERR_DEVICELOST, solange der Bildschirm gesperrt ist: nicht gezeigt, aber nicht kaputt.
    return d.ok(d.dev->Present(nullptr, nullptr, nullptr, nullptr), "Present");
}

bool D3d9Presenter::read_back(Surface& out) {
    Impl& d = *d_;
    if (!d.dev) return false;
    IDirect3DSurface9* back = nullptr;
    if (FAILED(d.dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back))) return false;
    D3DSURFACE_DESC desc = {};
    back->GetDesc(&desc);
    IDirect3DSurface9* copy = nullptr;
    bool ok = SUCCEEDED(d.dev->CreateOffscreenPlainSurface(desc.Width, desc.Height, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM,
                                                           &copy, nullptr)) &&
              SUCCEEDED(d.dev->GetRenderTargetData(back, copy));
    back->Release();
    D3DLOCKED_RECT lr = {};
    if (ok && SUCCEEDED(copy->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
        Surface img(static_cast<int>(desc.Width), static_cast<int>(desc.Height));
        for (UINT y = 0; y < desc.Height; ++y)
            std::memcpy(img.pixels() + static_cast<size_t>(y) * desc.Width,
                        static_cast<const char*>(lr.pBits) + static_cast<size_t>(y) * static_cast<size_t>(lr.Pitch),
                        static_cast<size_t>(desc.Width) * 4);
        copy->UnlockRect();
        out = std::move(img);
    } else {
        ok = false;
    }
    release(copy);
    return ok;
}

}  // namespace silver
