#ifndef SHADER_BINDINGS_MIX_H
#define SHADER_BINDINGS_MIX_H


#include "common/structs.h"


#define SET_IMAGE_A 0
#include "common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE_A, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image_a;
#endif


#define SET_IMAGE_B 1
#include "common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE_B, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image_b;
#endif


#define SET_PARAMS 2
#include "common/set_uniform_buffer.h"

#ifndef __cplusplus
layout(set = SET_PARAMS, binding = BINDING_UNIFORM) uniform _Params {
    MixParams params;
} _mix;
#endif


#endif // SHADER_BINDINGS_MIX_H