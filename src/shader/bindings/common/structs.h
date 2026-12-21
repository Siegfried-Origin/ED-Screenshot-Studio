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


struct MixParams
{
    float mixFactor;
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