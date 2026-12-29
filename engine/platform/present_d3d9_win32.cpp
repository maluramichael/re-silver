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

// Schon transformierter Eckpunkt (Bildschirmkoordinaten) mit Texturkoordinate.
struct Vertex {
    float x, y, z, rhw, u, v;
};
constexpr DWORD kVertexFormat = D3DFVF_XYZRHW | D3DFVF_TEX1;

UINT next_pow2(UINT v) {
    UINT p = 1;
    while (p < v) p *= 2;
    return p;
}

}  // namespace

struct D3d9Presenter::Impl {
    HMODULE dll = nullptr;
    IDirect3D9* d3d = nullptr;
    IDirect3DDevice9* dev = nullptr;
    HWND hwnd = nullptr;
    D3DPRESENT_PARAMETERS pp = {};
    IDirect3DTexture9* upload = nullptr;  // Systemspeicher, Quellbild
    IDirect3DTexture9* gpu = nullptr;     // Grafikspeicher, gleiche Größe: daraus wird gezeichnet
    int src_w = 0, src_h = 0;
    UINT tex_w = 0, tex_h = 0;
    bool pow2 = false;                   // alte Karten: nur Texturgrößen aus Zweierpotenzen
    IDirect3DTexture9* panel = nullptr;  // performance display; managed pool, so it survives a Reset
    UINT panel_w = 0, panel_h = 0;
    int image_w = 0, image_h = 0;
    uint32_t panel_revision = 0;
    const re::perf::Image* overlay = nullptr;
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
        release(panel);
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

    // Quellbild in die Textur im Grafikspeicher bringen (Systemspeicher beschreiben, dann UpdateTexture).
    bool upload_image(const Surface& s) {
        D3DLOCKED_RECT lr = {};
        if (!ok(upload->LockRect(0, &lr, nullptr, 0), "LockRect")) return false;
        const size_t w = static_cast<size_t>(s.width()), h = static_cast<size_t>(s.height());
        const size_t pitch = static_cast<size_t>(lr.Pitch);
        char* bits = static_cast<char*>(lr.pBits);
        // Ist die Textur größer (Zweierpotenz), letzte Spalte und Zeile wiederholen: sonst mischt "glatt" am rechten
        // und unteren Rand ungeschriebene Texel hinein.
        const bool wider = tex_w > w;
        for (size_t y = 0; y < h; ++y) {
            char* row = bits + y * pitch;
            std::memcpy(row, s.pixels() + y * w, w * 4);
            if (wider) std::memcpy(row + w * 4, row + (w - 1) * 4, 4);
        }
        if (tex_h > h) std::memcpy(bits + h * pitch, bits + (h - 1) * pitch, (w + (wider ? 1 : 0)) * 4);
        upload->UnlockRect(0);
        return ok(dev->UpdateTexture(upload, gpu), "UpdateTexture");
    }

    void read_caps(const D3DCAPS9& caps) {
        linear_ok = (caps.TextureFilterCaps & D3DPTFILTERCAPS_MINFLINEAR) != 0 &&
                    (caps.TextureFilterCaps & D3DPTFILTERCAPS_MAGFLINEAR) != 0;
        pow2 = (caps.TextureCaps & D3DPTEXTURECAPS_POW2) != 0 &&
               (caps.TextureCaps & D3DPTEXTURECAPS_NONPOW2CONDITIONAL) == 0;
    }

    // Zustände je Bild: ein Reset setzt sie zurück.
    void set_states(D3DTEXTUREFILTERTYPE filter) const {
        dev->SetRenderState(D3DRS_LIGHTING, FALSE);
        dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        dev->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
        dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        dev->SetSamplerState(0, D3DSAMP_MINFILTER, filter);
        dev->SetSamplerState(0, D3DSAMP_MAGFILTER, filter);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    }

    UINT texture_size(int v) const { return pow2 ? next_pow2(static_cast<UINT>(v)) : static_cast<UINT>(v); }

    // The panel of the display in its texture, uploaded only when it changes. false: the game goes on without it.
    bool upload_panel(const re::perf::Image& i) {
        if (!panel || image_w != i.width || image_h != i.height) {
            release(panel);
            panel_w = texture_size(i.width), panel_h = texture_size(i.height);
            image_w = i.width, image_h = i.height;
            panel_revision = 0;
            if (FAILED(dev->CreateTexture(panel_w, panel_h, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &panel, nullptr)))
                return false;
        }
        if (panel_revision == i.revision) return true;
        D3DLOCKED_RECT lr = {};
        if (FAILED(panel->LockRect(0, &lr, nullptr, 0))) return false;
        const size_t w = static_cast<size_t>(i.width);
        for (size_t y = 0; y < static_cast<size_t>(i.height); ++y)
            std::memcpy(static_cast<char*>(lr.pBits) + y * static_cast<size_t>(lr.Pitch), i.pixels + y * w, w * 4);
        panel->UnlockRect(0);
        panel_revision = i.revision;
        return true;
    }

    // Over the picture, inside its scene: straight alpha, point sampled.
    void draw_panel(const re::perf::Image& i) {
        if (!upload_panel(i)) return;
        const float x0 = static_cast<float>(i.x) - 0.5f, y0 = static_cast<float>(i.y) - 0.5f;
        const float x1 = x0 + static_cast<float>(i.width * i.scale), y1 = y0 + static_cast<float>(i.height * i.scale);
        const float u = static_cast<float>(i.width) / static_cast<float>(panel_w);
        const float v = static_cast<float>(i.height) / static_cast<float>(panel_h);
        const Vertex quad[4] = {{x0, y0, 0, 1, 0, 0}, {x1, y0, 0, 1, u, 0}, {x0, y1, 0, 1, 0, v}, {x1, y1, 0, 1, u, v}};
        set_states(D3DTEXF_POINT);
        dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        dev->SetTexture(0, panel);
        dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
        dev->SetTexture(0, nullptr);
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    }

    // Die Textur als Rechteck r zeichnen (ragt es über den Rand, schneidet die Karte ab), Rest schwarz. Die halbe
    // Pixelverschiebung legt Pixelmitte auf Texelmitte: ganzzahlig vergrößert trifft jeder Pixel genau sein Quellpixel
    // (StretchRect tat das nicht: auf einer RTX 3090 wanderte das Bild bis zum rechten Rand um 3 Pixel).
    bool draw(const ViewRect& r, bool smooth) {
        const float x0 = static_cast<float>(r.x) - 0.5f, y0 = static_cast<float>(r.y) - 0.5f;
        const float x1 = x0 + static_cast<float>(r.w), y1 = y0 + static_cast<float>(r.h);
        const float u = static_cast<float>(src_w) / static_cast<float>(tex_w);
        const float v = static_cast<float>(src_h) / static_cast<float>(tex_h);
        const Vertex quad[4] = {{x0, y0, 0, 1, 0, 0}, {x1, y0, 0, 1, u, 0}, {x0, y1, 0, 1, 0, v}, {x1, y1, 0, 1, u, v}};
        set_states(smooth && linear_ok ? D3DTEXF_LINEAR : D3DTEXF_POINT);
        if (!ok(dev->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0, 0, 0), 1.0f, 0), "Clear") ||
            !ok(dev->BeginScene(), "BeginScene"))
            return false;
        dev->SetTexture(0, gpu);
        dev->SetFVF(kVertexFormat);
        const HRESULT hr = dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
        dev->SetTexture(0, nullptr);  // sonst hielte das Gerät die Textur über ein Reset
        if (overlay) draw_panel(*overlay);
        dev->EndScene();
        return ok(hr, "DrawPrimitiveUP");
    }

    // Nach bestandenem TestCooperativeLevel ist jeder Fehler außer DEVICELOST endgültig (zu wenig Grafikspeicher,
    // Zeichnen nicht möglich ...): sonst bliebe das Fenster eingefroren, statt auf GDI zu wechseln.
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
        const UINT need_w = pow2 ? next_pow2(static_cast<UINT>(w)) : static_cast<UINT>(w);
        const UINT need_h = pow2 ? next_pow2(static_cast<UINT>(h)) : static_cast<UINT>(h);
        if (need_w > max_w || need_h > max_h) {
            fail("Bild " + std::to_string(w) + "x" + std::to_string(h) + " ist größer als die Grafikkarte erlaubt (" +
                 std::to_string(max_w) + "x" + std::to_string(max_h) + ")");
            return false;
        }
        tex_w = need_w;
        tex_h = need_h;
        if (!ok(dev->CreateTexture(tex_w, tex_h, 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM, &upload, nullptr),
                "Textur im Systemspeicher") ||
            !ok(dev->CreateTexture(tex_w, tex_h, 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &gpu, nullptr),
                "Textur im Grafikspeicher")) {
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
    d.read_caps(caps);
    // Nur 32 Bit je Pixel: das Quellbild ist X8R8G8B8, read_back setzt es auch für das Ziel voraus.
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

void D3d9Presenter::set_overlay(const re::perf::Image* overlay) {
    d_->overlay = overlay;
}

bool D3d9Presenter::present(const Surface& s, const ViewRect& r, const SIZE& client, bool smooth) {
    Impl& d = *d_;
    const int client_w = static_cast<int>(client.cx), client_h = static_cast<int>(client.cy);
    if (d.failed || client_w <= 0 || client_h <= 0 || r.w <= 0 || r.h <= 0) return false;
    if (!d.usable() || !d.ensure_backbuffer(client_w, client_h) || !d.ensure_source(s.width(), s.height()))
        return false;
    if (!d.upload_image(s)) return false;
    if (!d.draw(r, smooth)) return false;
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
