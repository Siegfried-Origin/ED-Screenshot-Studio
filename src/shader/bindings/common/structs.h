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

struct ExposureParams
{
    float exposure;
};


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

    // Tone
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

#endif // STRUCTS_BINDING_H
