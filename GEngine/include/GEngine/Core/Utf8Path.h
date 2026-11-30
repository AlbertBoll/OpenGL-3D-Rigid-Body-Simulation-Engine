#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace GEngine
{
    // Project URIs and SDL paths contain UTF-8 bytes even on Windows.
    inline std::filesystem::path PathFromUtf8(std::string_view bytes)
    {
        return std::filesystem::path(std::u8string(bytes.begin(), bytes.end()));
    }
}
