#pragma once

#include <app/ImageViewer.h>

#include <imgui.h>

#include <string>


// Complete description of the edits of an image: everything needed to get the
// same result again from the original capture.
//
// A new setting needs a member here, a line in the field list of
// ImageSettings.cpp (history, comparison, files, presets) and a line in
// GUI::applySettings().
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

    float bloomMix      = 0.0f;

    float depthOfFieldBlur  = 0.0f;
    float depthOfFieldRange = 0.0f;

    // Depth of field rendering: 0 hybrid, 1 layered.
    int depthOfFieldMode    = 0;

    // Aperture shape: polygonal (blades) or circular.
    bool apertureBlades     = true;
    int apertureBladeCount  = 7;
    float apertureRotation  = 0.0f;
    float apertureCurvature = 0.0f;

    // The settings below only make sense for a given image: they are neither
    // copied to other images nor saved in presets.

    // Focus point of the depth of field (image space).
    ImVec2 focusPoint = ImVec2(0.0f, 0.0f);

    ImageViewer::CropState crop;

    // These settings with the adjustments of another image, keeping the focus
    // point and the crop.
    ImageSettings withAdjustmentsOf(const ImageSettings& other) const;

    bool operator==(const ImageSettings& other) const;
    bool operator!=(const ImageSettings& other) const { return !(*this == other); }
};


enum class SettingsScope
{
    All,            // Everything, to edit the same image again
    Adjustments     // Without the focus point and the crop
};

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
