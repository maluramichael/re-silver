#pragma once
// Command line and environment of the process without <windows.h>. The arguments come from re::command_line().
#include <string>
#include <vector>

namespace silver {

// argv[0] is a placeholder, the arguments start at 1.
int process_argc();
char** process_argv();
// Outside Windows: called by main() before anybody reads the command line.
void set_process_args(int argc, char** argv);
// UTF-8 arguments in the encoding the file functions of the engine take (core/file.h).
std::vector<std::string> engine_arguments(std::vector<std::string> utf8);

// Sets an environment variable of this process (Windows: _putenv_s, else setenv).
void set_process_env(const char* name, const char* value);

}  // namespace silver
