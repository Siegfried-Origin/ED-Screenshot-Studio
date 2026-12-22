#ifndef SHADER_BINDINGS_CUTOUT_UNDERLAY_H
#define SHADER_BINDINGS_CUTOUT_UNDERLAY_H


#include "../common/structs.h"


#define SET_COVERAGE 0
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_COVERAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_coverage;
#endif


#define SET_PARAMS 1
#include "../common/set_uniform_buffer.h"

#ifndef __cplusplus
layout(set = SET_PARAMS, binding = BINDING_UNIFORM) uniform _Params {
    CutoutParams params;
} _cutout;
#endif


struct CutoutUnderlayParams
{
    // 1 when the target holds linear colors, 0 when they are sRGB encoded.
    int linearTarget;
};

#ifndef __cplusplus
layout(push_constant) uniform _PushConstants {
    CutoutUnderlayParams params;
} _underlay;
#endif


#endif // SHADER_BINDINGS_CUTOUT_UNDERLAY_H
