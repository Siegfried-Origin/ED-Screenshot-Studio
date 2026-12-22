#pragma once

#include <filesystem>
#include <string>


namespace io
{
    // Replaces the characters which Windows does not allow in a file name
    // (UTF-8).
    std::string validFileName(std::string name);

    // Path of a new file: a number is added to the name (UTF-8, without the
    // extension) when it already exists.
    std::filesystem::path uniquePath(
        const std::filesystem::path& folder,
        const std::string& stem,
        const std::string& extension
    );
}
