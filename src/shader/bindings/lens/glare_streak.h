#ifndef SHADER_BINDINGS_GLARE_STREAK_H
#define SHADER_BINDINGS_GLARE_STREAK_H


#include "../common/structs.h"

// A workgroup covers GLARE_STREAK_GROUP_SIZE x GLARE_STREAK_GROUP_SIZE pixels.
#define GLARE_STREAK_GROUP_SIZE 8

// Each pass reads this number of samples: the length of the streak is
// multiplied by it.
#define GLARE_STREAK_SAMPLES    4

// Number of mip levels of the light sources. The last one gives the average of
// the sources over blocks of 8 x 8 pixels.
#define GLARE_SOURCE_MIPS       4


struct GlareStreakParams
{
    // Fraction of the light left at a distance of one pixel, per channel, and
    // intensity of the result.
    vec4 decayIntensity;

    // Direction of the streak (unit vector, pixels).
    vec2 direction;

    // Distance between two samples (pixels).
    float spacing;

    // Not 0 for the first pass, which reads the light sources.
    int firstPass;

    // Not 0 to add the result to the image instead of replacing it.
    int accumulate;
};


#define SET_IMAGE 0
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif


#define SET_TARGET 1
#include "../common/set_storage_image.h"

#ifndef __cplusplus
layout(set = SET_TARGET, binding = BINDING_STORAGE_IMAGE, rgba16f) uniform image2D o_target;
#endif


#ifndef __cplusplus
layout(push_constant) uniform _Params {
    GlareStreakParams params;
} _streak;
#endif


#endif // SHADER_BINDINGS_GLARE_STREAK_H
