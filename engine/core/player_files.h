#pragma once

#include <re/file.h>
#include <re/user_dir.h>

namespace silver {

inline constexpr char kPlayerAppId[] = "re-silver";
inline constexpr char kSettingsFile[] = "silver.ini";
inline constexpr char kLauncherSettingsFile[] = "launcher.ini";

struct PlayerFiles {
    std::string dir;

    std::string settings() const { return re::join_path(dir, kSettingsFile); }
    std::string saves() const { return re::join_path(dir, "saves"); }
    std::string log() const { return re::join_path(dir, "silver.log"); }
    std::string mods() const { return re::join_path(dir, "mods"); }
};

inline PlayerFiles player_files(const std::string& program_dir = re::executable_dir()) {
    return {re::data_dir(kPlayerAppId, program_dir)};
}

}  // namespace silver
