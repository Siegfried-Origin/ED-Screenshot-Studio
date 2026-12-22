#ifndef SMAA_COMMON_GLSL
#define SMAA_COMMON_GLSL

// Common configuration of the reference SMAA implementation
// See: https://github.com/iryoku/smaa
//
// SMAA_RT_METRICS must be defined by the including shader before this file
// as vec4(1.0 / width, 1.0 / height, width, height) of the processed image.

#ifndef SMAA_RT_METRICS
#error SMAA_RT_METRICS must be defined before including smaa_common.glsl
#endif

#define SMAA_GLSL_4

// Contrast of an edge, on perceptual values. Lower than the ULTRA preset
// (0.05): the captures are dark, and often brightened afterwards.
#define SMAA_THRESHOLD 0.03

// Maximum values supported by the precomputed area texture: quality is
// favored over performance for screenshot processing.
#define SMAA_MAX_SEARCH_STEPS 112
#define SMAA_MAX_SEARCH_STEPS_DIAG 20
#define SMAA_CORNER_ROUNDING 25

#include <SMAA.hlsl>

#endif // SMAA_COMMON_GLSL
