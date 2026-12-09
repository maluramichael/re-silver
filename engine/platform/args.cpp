#include "platform/args.h"

#include <stdlib.h>

namespace silver {

#ifdef _WIN32

int process_argc() {
    return __argc;
}

char** process_argv() {
    return __argv;
}

void set_process_args(int, char**) {}

void set_process_env(const char* name, const char* value) {
    _putenv_s(name, value);
}

#else

namespace {
int g_argc = 0;
char** g_argv = nullptr;
}  // namespace

int process_argc() {
    return g_argc;
}

char** process_argv() {
    return g_argv;
}

void set_process_args(int argc, char** argv) {
    g_argc = argc;
    g_argv = argv;
}

void set_process_env(const char* name, const char* value) {
    setenv(name, value, 1);
}

#endif

}  // namespace silver
