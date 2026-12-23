// re-silver-launcher.exe: the box of anvil with what silver_launcher.cpp declares (docs/launcher.md).
#include <windows.h>

#include <cstdlib>

#include "silver_launcher.h"

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    silver::launcher::View view(silver::launcher::theme());
    silver::launcher::Launcher launcher(silver::launcher::info(), view);
    return re::launcher::ui::run(launcher, view, __argc, __argv);
}
