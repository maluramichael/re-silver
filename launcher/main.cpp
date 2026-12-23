// re-silver-launcher.exe: the box of anvil with what silver_launcher.cpp declares (docs/launcher.md).
#ifdef _WIN32
#include <windows.h>

#include <cstdlib>
#endif

#include "silver_launcher.h"

namespace {

int launcher_main(int argc, char** argv) {
    silver::launcher::View view(silver::launcher::theme());
    silver::launcher::Launcher launcher(silver::launcher::info(), view);
    return re::launcher::ui::run(launcher, view, argc, argv);
}

}  // namespace

#ifdef _WIN32
// A window program: no console opens beside the launcher.
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return launcher_main(__argc, __argv);
}
#else
int main(int argc, char** argv) {
    return launcher_main(argc, argv);
}
#endif
