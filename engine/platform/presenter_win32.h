#pragma once
// Picture output of the Win32 window: Direct3D 9 when wanted and possible, else GDI. It knows no Window, every call
// gets the target and the presentation it needs.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "platform/os.h"
#include "re/perf.h"

namespace silver {

class D3d9Presenter;
class Surface;

// Where and how a picture is shown.
struct PresentTarget {
    HWND window = nullptr;
    SIZE client = {};  // size of its client area
    bool integer = true;
    bool blur = true;
    bool background = false;  // Direct3D shows in a hidden window of its own; a minimised window gets nothing from GDI
    const re::perf::Image* overlay = nullptr;  // the performance display, nullptr: none
};

class Presenter {
public:
    Presenter();
    ~Presenter();
    Presenter(const Presenter&) = delete;
    Presenter& operator=(const Presenter&) = delete;
    Presenter(Presenter&&) = delete;
    Presenter& operator=(Presenter&&) = delete;

    // The three below: see the functions of the same name in Window.
    void set_output(bool direct3d, bool smooth);
    std::string output_info() const;
    bool read_presented(Surface& out);

    bool wants_direct3d() const { return want_d3d_; }
    void present(const Surface& s, const PresentTarget& target);
    // Frees the Direct3D device and the hidden window. Must happen before the window of present is destroyed.
    void close();

private:
    HWND output_window(const PresentTarget& target);
    bool present_direct3d(const Surface& s, const PresentTarget& target);

    bool want_d3d_ = false, smooth_ = false, d3d_tried_ = false;
    std::unique_ptr<D3d9Presenter> d3d_;
    HWND probe_ = nullptr;            // background mode: target for Direct3D, never shown
    bool presented_ = false;          // the last picture arrived through Direct3D
    std::string d3d_note_;            // why GDI, when Direct3D was wanted
    std::vector<uint32_t> backdrop_;  // GDI: picture of the blurred borders
};

}  // namespace silver
