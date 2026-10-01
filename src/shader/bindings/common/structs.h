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


struct StandardAdjustmentsParams
{
    float contrast;
    float highlights;
    float shadows;
    float white;
    float black;
    float clarity;
    float vibrance;
    float saturation;
    float gamma;
};


struct SMAAParams
{
    // Edge detection threshold on perceptual values
    float threshold;
    // Relative depth difference considered as a geometric edge
    float predicationThreshold;
    // 1 when a depth buffer is available
    uint usePredication;
    // Corner rounding in [0, 100] (blending weight pass)
    float cornerRounding;
};

#endif // STRUCTS_BINDING_H