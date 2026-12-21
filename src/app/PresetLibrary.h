#pragma once

#include <app/ImageSettings.h>

#include <filesystem>
#include <string>
#include <vector>


// Presets of the user: named adjustments which can be applied to any image.
// Each one is a file, in the preferences directory of the application.
class PresetLibrary
{
public:
    PresetLibrary();

    // Names of the presets (UTF-8), in alphabetical order.
    const std::vector<std::string>& names() const { return _names; }

    bool contains(const std::string& name) const;

    // True when the name can be used for a preset, i.e. for its file.
    static bool isValidName(const std::string& name);

    // These functions throw an exception when the file cannot be accessed.
    ImageSettings load(const std::string& name) const;
    void save(const std::string& name, const ImageSettings& settings);
    void remove(const std::string& name);

private:
    std::filesystem::path filepath(const std::string& name) const;

    // Lists the preset files again.
    void refresh();

    std::filesystem::path _directory;
    std::vector<std::string> _names;

    // Extension of the preset files.
    static constexpr const char* Extension = ".edss";
};
