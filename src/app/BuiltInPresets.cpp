#include <app/BuiltInPresets.h>


// Rules of these presets:
// - none of their settings reads the ZBuffer: they give the same look to the
//   captures without one;
// - they choose their tone mapping, whatever the default one is. AgX and AgX
//   Punchy darken the shadows of the captures, hence the exposure, the shadows
//   and the blacks;
// - the bloom stays very low: the lights of the game can be a hundred times
//   brighter than the white.
namespace {

// Brings out the faint clouds, without turning the stars into spots.
ImageSettings nebula()
{
    ImageSettings settings;

    settings.toneMapping    = TONE_MAPPING_AGX;
    settings.exposure       = 1.1f;
    settings.contrast       = 0.15f;
    settings.highlights     = -0.3f;
    settings.shadows        = 0.15f;
    settings.blacks         = 0.1f;
    settings.clarity        = 0.3f;
    settings.vibrance       = 0.4f;
    settings.saturation     = 0.1f;
    settings.bloomMix       = 0.01f;
    settings.vignette       = -0.15f;

    return settings;
}


// Opens the shadows of the cockpit and keeps the lamps and the interface under
// control. No bloom: the lamps are close to the camera.
ImageSettings nightCockpit()
{
    ImageSettings settings;

    settings.toneMapping    = TONE_MAPPING_AGX;
    settings.exposure       = 1.5f;
    settings.contrast       = 0.1f;
    settings.highlights     = -0.4f;
    settings.shadows        = 0.45f;
    settings.blacks         = 0.15f;
    settings.clarity        = 0.15f;
    settings.vibrance       = 0.25f;
    settings.vignette       = -0.15f;

    return settings;
}


// Relief of the ground, and colors of the sky.
ImageSettings surface()
{
    ImageSettings settings;

    settings.toneMapping    = TONE_MAPPING_AGX;
    settings.exposure       = 0.9f;
    settings.contrast       = 0.15f;
    settings.highlights     = -0.45f;
    settings.shadows        = 0.35f;
    settings.blacks         = 0.1f;
    settings.texture        = 0.25f;
    settings.clarity        = 0.3f;
    settings.vibrance       = 0.3f;
    settings.vignette       = -0.1f;

    return settings;
}


// Details of the structures, between dark hulls and bright lights.
ImageSettings station()
{
    ImageSettings settings;

    settings.toneMapping    = TONE_MAPPING_AGX_PUNCHY;
    settings.exposure       = 1.0f;
    settings.highlights     = -0.4f;
    settings.shadows        = 0.5f;
    settings.blacks         = 0.15f;
    settings.texture        = 0.25f;
    settings.clarity        = 0.2f;
    settings.vibrance       = -0.05f;
    settings.bloomMix       = 0.01f;

    return settings;
}

} // namespace


const std::vector<BuiltInPreset>& builtInPresets()
{
    static const std::vector<BuiltInPreset> presets = {
        { "Nebula",         nebula() },
        { "Night Cockpit",  nightCockpit() },
        { "Surface",        surface() },
        { "Station",        station() }
    };

    return presets;
}
