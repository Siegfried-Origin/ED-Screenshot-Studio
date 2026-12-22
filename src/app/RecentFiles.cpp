#include <app/RecentFiles.h>
#include <app/Preferences.h>

#include <io/TextFile.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <exception>
#include <sstream>
#include <string>


namespace {

// One path by line
std::filesystem::path listPath()
{
    return preferencesDirectory() / "recent.txt";
}

} // namespace


void RecentFiles::add(const std::filesystem::path& filepath)
{
    // Another window of the application may have changed the list.
    load();

    if (!_paths.empty() && _paths.front() == filepath) {
        return;
    }

    _paths.erase(std::remove(_paths.begin(), _paths.end(), filepath), _paths.end());
    _paths.insert(_paths.begin(), filepath);

    if (_paths.size() > MaxCount) {
        _paths.resize(MaxCount);
    }

    save();
}


void RecentFiles::remove(const std::filesystem::path& filepath)
{
    load();

    const auto removed = std::remove(_paths.begin(), _paths.end(), filepath);

    if (removed != _paths.end()) {
        _paths.erase(removed, _paths.end());
        save();
    }
}


void RecentFiles::rename(const std::filesystem::path& from, const std::filesystem::path& to)
{
    load();

    const auto renamed = std::find(_paths.begin(), _paths.end(), from);

    if (renamed != _paths.end()) {
        *renamed = to;
        save();
    }
}


void RecentFiles::clear()
{
    _paths.clear();
    save();
}


void RecentFiles::load()
{
    try {
        std::istringstream stream(io::readTextFile(listPath()));
        std::string line;

        _paths.clear();

        while (_paths.size() < MaxCount && std::getline(stream, line)) {
            if (!line.empty()) {
                _paths.push_back(std::filesystem::u8path(line));
            }
        }
    }
    catch (const std::exception&) {
        // First run: the list is still empty.
    }
}


void RecentFiles::save() const
{
    std::string text;

    for (const std::filesystem::path& filepath : _paths) {
        text += filepath.u8string() + "\n";
    }

    try {
        io::writeTextFile(listPath(), text);
    }
    catch (const std::exception& e) {
        SDL_Log("Failed to remember the recent files: %s", e.what());
    }
}
