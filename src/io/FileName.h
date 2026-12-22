#pragma once

#include <filesystem>
#include <functional>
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

    // Writes a file aside, with the same extension, then moves it in place: a
    // failure neither damages an existing file nor leaves a truncated one.
    // The creation date of an existing file is kept: it tells when a capture was
    // taken. write receives the path to write to, and throws an exception on failure.
    void replaceFile(
        const std::filesystem::path& filepath,
        const std::function<void(const std::filesystem::path&)>& write
    );

    // File being written by replaceFile().
    bool isTemporaryFile(const std::filesystem::path& filepath);
}
