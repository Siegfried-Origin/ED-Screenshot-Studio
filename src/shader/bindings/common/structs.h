#ifndef STRUCTS_BINDING_H
#define STRUCTS_BINDING_H

#ifdef __cplusplus

#include <glm/glm.hpp>

using vec2 = glm::vec2;
using vec3 = glm::vec3;
using vec4 = glm::vec4;

using mat3 = glm::mat3;
using mat4 = glm::mat4;

using uint = uint32_t;

#else

#endif // __cplusplus

// Operators mapping the linear image, whose highlights go over 1, to the
// range of the display.
#define TONE_MAPPING_NONE       0   // Clips the highlights
#define TONE_MAPPING_AGX        1   // Soft contrast, neutral colors
#define TONE_MAPPING_AGX_PUNCHY 2   // AgX with more contrast and saturation
#define TONE_MAPPING_ACES       3   // Strong contrast

struct ToneMappingParams
{
    // One of the TONE_MAPPING_* values.
    int toneMapping;
};


struct MixParams
{
    float mixFactor;
};


struct DepthOfFieldParams
{
    // Raw ZBuffer depth at the focus point, > 0. The ZBuffer of Elite
    // Dangerous uses a reversed projection with an infinite far plane: the
    // raw depth is near / distance, 0 for the sky.
    float focusDepth;

    // Circle of confusion radius of the far background (full resolution
    // pixels). 0 disables the effect.
    float blurRadius;

    // Part of the scene kept sharp around the focus, in [0, 1): the
    // background starts to blur at distance focus / (1 - focusRange), the
    // foreground at focus / (1 + focusRange).
    float focusRange;

    // Circle of confusion radius limit (full resolution pixels).
    float maxRadius;

    // Ratio between the full and the processing resolutions (power of 2).
    float downscale;

    // Size of the max CoC tiles (processing resolution pixels).
    float tileSize;

    // Shape of the aperture: number of diaphragm blades, < 3 for a circular
    // aperture, rotation of the polygon (radians) and curvature of the blades
    // in [0, 1] (0: straight edges, 1: circular aperture).
    float bladeCount;
    float bladeRotation;
    float bladeCurvature;

    // Area of the aperture relative to the disc of the same radius.
    float apertureAreaRatio;

    // Rendering mode: 0 = hybrid (gather + scattered highlights), 1 = layered.
    float layered;
};


// Adjustments of the Basic panel of Lightroom. Unless noted otherwise, the
// parameters are in [-1, 1] (-100 to +100 in Lightroom), 0 leaves the image
// unchanged.
struct StandardAdjustmentsParams
{
    // White balance, relative to the white of the image: blue to yellow and
    // green to magenta.
    float temperature;
    float tint;

    // Tone, with the exposure in stops
    float exposure;
    float contrast;
    float highlights;
    float shadows;
    float whites;
    float blacks;

    // Presence
    float texture;
    float clarity;
    float vibrance;
    float saturation;

    // Power applied to the luminance, > 0 (1 leaves the image unchanged).
    float gamma;
};


// Effects of the lens and of the film, on the linear image.
struct LensParams
{
    // Lateral chromatic aberration, in [0, 1].
    float chromaticAberration;

    // Strength of the diffraction spikes and of the halation, 0 to disable
    // them.
    float spikes;
    float halation;

    // Luminance over which a pixel is a light source for these two effects.
    float glareThreshold;

    // Ratio between the full resolution and the one of the light sources.
    int glareDownscale;
};


// Adjusted color ranges, in the order of their hue (as Lightroom).
#define COLOR_MIXER_RED     0
#define COLOR_MIXER_ORANGE  1
#define COLOR_MIXER_YELLOW  2
#define COLOR_MIXER_GREEN   3
#define COLOR_MIXER_AQUA    4
#define COLOR_MIXER_BLUE    5
#define COLOR_MIXER_PURPLE  6
#define COLOR_MIXER_MAGENTA 7
#define COLOR_MIXER_COLORS  8

struct ColorGradingParams
{
    // Hue (x), saturation (y) and luminance (z) of each color range, in
    // [-1, 1].
    vec4 colorMixer[COLOR_MIXER_COLORS];

    // Not 0 when the mixer changes the image.
    int colorMixerEnabled;

    // Vignette: brightness of the corners in [-1, 1] (0 disables it), size of
    // the untouched center and softness of the transition in [0, 1], shape in
    // [-1, 1] (from the shape of the frame to a circle).
    float vignetteAmount;
    float vignetteMidpoint;
    float vignetteFeather;
    float vignetteRoundness;

    // Frame of the vignette: the crop rectangle, axis-aligned once the image
    // is rotated around its center (see ImageViewer::CropGeometry). Cosine
    // and sine of the rotation, center and half size (pixels).
    float frameCos;
    float frameSin;
    float frameCenterX;
    float frameCenterY;
    float frameHalfWidth;
    float frameHalfHeight;
};


// Number of values of the tone curves, uniformly spread over [0, 1].
#define TONE_CURVE_SIZE 257

// Last adjustments, on the image as displayed.
struct FinishingParams
{
    // Tone curves, on sRGB encoded values: red, green and blue channels (rgb)
    // and curve applied to all the channels beforehand (a).
    vec4 toneCurves[TONE_CURVE_SIZE];

    // Not 0 when the curves change the image.
    int toneCurvesEnabled;

    // Film grain: strength and irregularity in [0, 1], size in pixels.
    float grainAmount;
    float grainSize;
    float grainRoughness;
};

#endif // STRUCTS_BINDING_H
