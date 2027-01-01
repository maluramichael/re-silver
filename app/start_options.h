#pragma once

#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace silver {

enum ExitCode : int { kExitOk = 0, kExitFailed = 1, kExitBadOption = 2, kExitNoGame = 3 };

struct BadOption : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct NoGameData : std::runtime_error {
    using std::runtime_error::runtime_error;
};

std::string option_path(const std::string& option, std::string value);
void open_start_log(const std::string& path);
void write_cli_line(const std::string& line, bool error = false);

// The launcher queries are separate commands, handled before the engine opens its log or selects a start mode.
std::optional<int> run_start_query(const std::vector<std::string>& args);

}  // namespace silver
