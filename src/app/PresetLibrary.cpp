#include <app/PresetLibrary.h>

#include <io/TextFile.h>

#include <SDL3/SDL.h>

#include <config.h>

#include <algorithm>
#include <stdexcept>


PresetLibrary::PresetLibrary()
{
    // Without a preferences directory there are no presets, and saving one
    // reports an error.
    if (char* preferences = SDL_GetPrefPath(nullptr, APP_NAME_STR)) {
        _directory = std::filesystem::u8path(preferences) / "Presets";
        SDL_free(preferences);
    }

    refresh();
}


bool PresetLibrary::contains(const std::string& name) const
{
    return std::find(_names.begin(), _names.end(), name) != _names.end();
}


bool PresetLibrary::isValidName(const std::string& name)
{
    // Windows does not allow these characters in file names, nor a space or a
    // dot at the end.
    return !name.empty()
        && name.find_first_of("<>:\"/\\|?*") == std::string::npos
        && std::none_of(name.begin(), name.end(), [](char c) { return (unsigned char)c < 0x20; })
        && name.front() != ' '
        && name.back() != ' '
        && name.back() != '.';
}


ImageSettings PresetLibrary::load(const std::string& name) const
{
    ImageSettings settings;

    if (!parseSettings(io::readTextFile(filepath(name)), settings)) {
        throw std::runtime_error("Not a valid preset: " + filepath(name).u8string());
    }

    return settings;
}


void PresetLibrary::save(const std::string& name, const ImageSettings& settings)
{
    if (_directory.empty()) {
        throw std::runtime_error("No preferences directory to save the presets in");
    }

    std::filesystem::create_directories(_directory);
    io::writeTextFile(filepath(name), serializeSettings(settings, SettingsScope::Adjustments));

    refresh();
}


void PresetLibrary::remove(const std::string& name)
{
    std::filesystem::remove(filepath(name));

    refresh();
}


std::filesystem::path PresetLibrary::filepath(const std::string& name) const
{
    return _directory / std::filesystem::u8path(name + Extension);
}


void PresetLibrary::refresh()
{
    _names.clear();

    std::error_code error;

    for (std::filesystem::directory_iterator it(_directory, error), end; !error && it != end; it.increment(error)) {
        if (it->path().extension() == Extension) {
            _names.push_back(it->path().stem().u8string());
        }
    }

    std::sort(_names.begin(), _names.end());
}
