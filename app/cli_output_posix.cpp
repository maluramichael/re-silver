#ifndef _WIN32
#include "start_options.h"

#include <cstdio>

namespace silver {

void write_cli_line(const std::string& line, bool error) {
    auto* out = error ? stderr : stdout;
    std::fwrite(line.data(), 1, line.size(), out);
    std::fputc('\n', out);
}

}  // namespace silver
#endif
