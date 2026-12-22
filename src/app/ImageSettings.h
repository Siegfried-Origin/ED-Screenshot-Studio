#pragma once

#include <app/ImageViewer.h>

#include <renderer/CutoutSettings.h>
#include <renderer/LocalMask.h>
#include <renderer/RetouchSpot.h>
#include <renderer/ToneCurve.h>

#include <shader/bindings/common/structs.h>

#include <imgui.h>

#include <array>
#include <string>
#include <vector>


// Complete description of the edits of an image: everything needed to get the
// same result again from the original capture.
//
// A new setting needs a member here, a line in the field list of
// ImageSettings.cpp (history, comparison, files, presets), a line in
// applyAdjustments() and its place in visitGroup() (reset of a section). A
// new setting of the masks only needs a member in LocalMask and a line in the
// field list of the masks.
struct ImageSettings
{
    // Image adjustments, see ImageProcessingRenderer for their meaning.
    float temperature   = 0.0f;
    float tint          = 0.0f;
    float exposure      = 0.0f;
    float contrast      = 0.0f;
    float highlights    = 0.0f;
    float shadows       = 0.0f;
    float whites        = 0.0f;
    float blacks        = 0.0f;
    float texture       = 0.0f;
    float clarity       = 0.0f;
    float vibrance      = 0.0f;
    float saturation    = 0.0f;
    float gamma         = 1.0f;

    // Value of ToneMapping, as an int for the combo box.
    int toneMapping     = 0;

    // Smooths the jagged edges of the game.
    bool antialiasing   = false;

    // Curve of all the channels, then red, green and blue ones.
    enum ToneCurveChannel
    {
        CurveRGB = 0,
        CurveRed,
        CurveGreen,
        CurveBlue,
        CurveCount
    };

    std::array<ToneCurve, CurveCount> toneCurves;

    // Color mixer, indexed by the COLOR_MIXER_* color ranges.
    std::array<float, COLOR_MIXER_COLORS> mixerHue          = {};
    std::array<float, COLOR_MIXER_COLORS> mixerSaturation   = {};
    std::array<float, COLOR_MIXER_COLORS> mixerLuminance    = {};

    float bloomMix      = 0.0f;

    // Effects of the lens and of the film. The diffraction spikes use the
    // aperture shape below.
    float halation              = 0.0f;
    float diffractionSpikes     = 0.0f;
    float diffractionLength     = 0.5f;
    float glareThreshold        = 0.8f;
    float chromaticAberration   = 0.0f;
    float chromaticAberrationSpread = 0.0f;

    float vignette              = 0.0f;
    float vignetteMidpoint      = 0.5f;
    float vignetteFeather       = 0.5f;
    float vignetteRoundness     = 0.0f;

    float grain                 = 0.0f;
    float grainSize             = 1.5f;
    float grainRoughness        = 0.5f;

    float depthOfFieldBlur  = 0.0f;
    float depthOfFieldRange = 0.0f;

    // Depth of field quality: 0 fast, 1 high.
    int depthOfFieldQuality = 0;

    // Aperture shape: polygonal (blades) or circular.
    bool apertureBlades     = true;
    int apertureBladeCount  = 7;
    float apertureRotation  = 0.0f;
    float apertureCurvature = 0.0f;

    // Fog, see ImageProcessingRenderer. The color is sRGB encoded.
    float fogAmount     = 0.0f;
    float fogDistance   = 0.5f;
    float fogSoftness   = 0.25f;
    glm::vec3 fogColor  = glm::vec3(0.75f, 0.8f, 0.85f);
    float fogSky        = 0.0f;

    // At most LOCAL_MASKS_MAX, of which BRUSH_MASKS_MAX painted ones.
    std::vector<LocalMask> masks;

    CutoutSettings cutout;

    // The settings below only make sense for a given image: they are neither
    // copied to other images nor saved in presets.

    // Focus point of the depth of field (image space).
    ImVec2 focusPoint = ImVec2(0.0f, 0.0f);

    ImageViewer::CropState crop;

    // Replaced spots, in the order they were made. At most RetouchSpotsMax.
    std::vector<RetouchSpot> retouches;

    // These settings with the adjustments of another image, keeping the focus
    // point, the crop and the retouched spots.
    ImageSettings withAdjustmentsOf(const ImageSettings& other) const;

    // The same, but also keeping what was made for this image: antialiasing,
    // depth of field, fog, local masks and cutout. For the built-in presets,
    // which only change the look.
    ImageSettings withLookOf(const ImageSettings& other) const;

    bool operator==(const ImageSettings& other) const;
    bool operator!=(const ImageSettings& other) const { return !(*this == other); }
};


enum class SettingsScope
{
    All,            // Everything, to edit the same image again
    Adjustments     // Without the focus point, the crop and the retouches
};

// Adjustments shown, and reset, together in the interface.
enum class SettingsGroup
{
    Light,
    Color,
    Detail,
    ToneCurve,
    ColorMixer,
    Glow,
    Vignette,
    LensAndFilm,
    DepthOfField,
    Fog,
    Cutout
};

// True when the settings of the group are the same.
bool sameGroup(SettingsGroup group, const ImageSettings& a, const ImageSettings& b);

// Copies the settings of the group only.
void copyGroup(SettingsGroup group, const ImageSettings& from, ImageSettings& to);

// Name of a type of mask for the user.
const char* localMaskTypeName(LocalMaskType type);

// Name, for the user, of the first setting which differs. Empty when the
// settings are the same.
std::string changedSettingName(const ImageSettings& a, const ImageSettings& b);

// Text form of the settings, one "name = value" per line.
std::string serializeSettings(const ImageSettings& settings, SettingsScope scope);

// Reads settings written by serializeSettings(). The settings missing from the
// text (e.g. written by an older version) are left untouched, unknown ones are
// ignored. Returns false, changing nothing, when the text does not hold
// settings.
bool parseSettings(const std::string& text, ImageSettings& settings);
