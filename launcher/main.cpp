// re-silver-launcher.exe: the box of anvil with what silver_launcher.cpp declares (docs/launcher.md).
#include <re/os.h>

#include "silver_launcher.h"

namespace {

int launcher_main(const std::vector<std::string>& arguments) {
    silver::launcher::View view(silver::launcher::theme());
    silver::launcher::Launcher launcher(silver::launcher::info(), view);
    return re::launcher::ui::run(launcher, view, arguments);
}

}  // namespace

#ifdef _WIN32
// A window program: no console opens beside the launcher.
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    return launcher_main(re::command_line());
}
#else
int main(int argc, char** argv) {
    re::set_command_line(argc, argv);
    return launcher_main(re::command_line());
}
#endif
