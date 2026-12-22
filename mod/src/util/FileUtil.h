#pragma once

#include <filesystem>
#include <string>


struct FileUtil
{
    // %USERPROFILE%\Pictures\ED Screenshot
    static std::filesystem::path getDefaultScreenshotFolder();

    // <folder>\Screenshot-YYYY-MM-DD-HHMMSS<extension>, with a numbered suffix
    // when a file with that name already exists. The file is written later on
    // the writer thread, so an empty file is created now to reserve the name.
    static std::filesystem::path reserveScreenshotPath(
        const std::filesystem::path& folder,
        const std::string& extension);
};
