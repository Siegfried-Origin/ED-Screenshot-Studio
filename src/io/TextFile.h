#pragma once

#include <filesystem>
#include <string>


namespace io
{
    // Read or write a whole text file. An exception is thrown on failure.
    std::string readTextFile(const std::filesystem::path& filepath);
    void writeTextFile(const std::filesystem::path& filepath, const std::string& text);
}
