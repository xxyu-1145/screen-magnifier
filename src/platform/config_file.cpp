#include "platform/config_file.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <filesystem>

namespace mag {
bool replace_config_file(const std::string& temporary, const std::string& target,
                         std::string& error) {
    const std::filesystem::path source(std::u8string(temporary.begin(), temporary.end()));
    const std::filesystem::path destination(std::u8string(target.begin(), target.end()));
    if (MoveFileExW(source.c_str(), destination.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        error.clear();
        return true;
    }
    const DWORD code = GetLastError();
    // Put the actionable reason first in the bounded product status area.
    error = "Windows error " + std::to_string(code) + " replacing '" + target + "'";
    return false;
}
}
