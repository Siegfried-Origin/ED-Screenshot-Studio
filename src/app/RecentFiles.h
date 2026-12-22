#pragma once

#include <cstddef>
#include <filesystem>
#include <vector>


// Last images opened or saved by the user, the most recent one first, kept
// between two runs. The ones only looked at in the library are left out: a few
// presses of the arrow keys would fill the list.
//
// A failure to write the list is only logged.
class RecentFiles
{
public:
    static constexpr size_t MaxCount = 10;

    RecentFiles() { load(); }

    const std::vector<std::filesystem::path>& paths() const { return _paths; }

    // Adds a file, or moves it back to the top.
    void add(const std::filesystem::path& filepath);

    // Do nothing when the file is not in the list.
    void remove(const std::filesystem::path& filepath);
    void rename(const std::filesystem::path& from, const std::filesystem::path& to);

    void clear();

private:
    void load();
    void save() const;

    std::vector<std::filesystem::path> _paths;
};
