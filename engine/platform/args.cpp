#include "platform/args.h"

#include <stdlib.h>

#include "re/os.h"

namespace silver {
namespace {

struct Arguments {
    std::vector<std::string> text{"silver"};
    std::vector<char*> pointers;
    Arguments() {
        for (std::string& a : re::command_line()) text.push_back(std::move(a));
        for (std::string& a : text) pointers.push_back(&a[0]);
    }
};

Arguments& arguments() {
    static Arguments a;
    return a;
}

}  // namespace

int process_argc() {
    return int(arguments().pointers.size());
}

char** process_argv() {
    return arguments().pointers.data();
}

void set_process_args(int argc, char** argv) {
    re::set_command_line(argc, argv);
}

void set_process_env(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

}  // namespace silver
