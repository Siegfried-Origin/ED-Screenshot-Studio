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

// ULTRA preset values. The threshold is not set here so the edge detection
// shader can drive it from its parameters.
#ifndef SMAA_THRESHOLD
#define SMAA_THRESHOLD 0.01
#endif
// Maximum values supported by the precomputed area texture: quality is
// favored over performance for screenshot processing.
#define SMAA_MAX_SEARCH_STEPS 112
#define SMAA_MAX_SEARCH_STEPS_DIAG 20
// Can be overridden by the including shader (e.g. with a uniform value)
#ifndef SMAA_CORNER_ROUNDING
#define SMAA_CORNER_ROUNDING 25
#endif

#include <SMAA.hlsl>

#endif // SMAA_COMMON_GLSL
