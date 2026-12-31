#pragma once
// Command line and environment of the process without <windows.h>. The arguments come from re::command_line(), UTF-8.
#include <string>
#include <vector>

namespace silver {

// argv[0] is a placeholder, the arguments start at 1.
int process_argc();
char** process_argv();
// Outside Windows: called by main() before anybody reads the command line.
void set_process_args(int argc, char** argv);

// Sets an environment variable of this process (Windows: _putenv_s, else setenv).
void set_process_env(const char* name, const char* value);

}  // namespace silver
