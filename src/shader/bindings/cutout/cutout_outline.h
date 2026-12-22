#ifndef SHADER_BINDINGS_CUTOUT_OUTLINE_H
#define SHADER_BINDINGS_CUTOUT_OUTLINE_H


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


struct CutoutOutlineParams
{
    // 0 for the search along the rows, 1 along the columns.
    int vertical;
};

#ifndef __cplusplus
layout(push_constant) uniform _PushConstants {
    CutoutOutlineParams params;
} _outline;
#endif


#endif // SHADER_BINDINGS_CUTOUT_OUTLINE_H
