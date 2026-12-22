#pragma once

#include <app/ImageSettings.h>

#include <vector>


// Presets shipped with the application, for the usual scenes of the game. They
// are not files: they can be neither replaced nor deleted, and a preset of the
// user can have the same name (see PresetLibrary).
struct BuiltInPreset
{
    // English name, translated when it is shown.
    const char* name;

    ImageSettings settings;
};

// In the order of the menus.
const std::vector<BuiltInPreset>& builtInPresets();
