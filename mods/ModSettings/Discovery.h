#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace mod_settings {
struct ConfigFile {
    std::wstring name;
    std::filesystem::path path;
    // When present, merge this file over path and save changes here.
    std::filesystem::path override_path;
};

struct NativeMod {
    std::wstring name;
    std::filesystem::path dll;
    std::vector<ConfigFile> files;
};

struct Discovery {
    std::vector<NativeMod> mods;
    std::vector<ConfigFile> unassigned;
};

Discovery discover(const std::filesystem::path& game_root);

// Pass the final OS path from the open handle, or the proposed path for a new file.
// A Vortex deployment link is allowed only when the manifest and file agree.
bool trusted_config_target(const std::filesystem::path& deployed_ini,
                           const std::filesystem::path& resolved_target,
                           const std::filesystem::path& game_root);
}
