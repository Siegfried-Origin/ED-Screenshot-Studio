#include "common/structs.h"

#define SET_IMAGE 0
#include "common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif

#define SET_TONEMAP 1
#include "common/set_uniform_buffer.h"

#ifndef __cplusplus
layout(set = SET_TONEMAP, binding = BINDING_UNIFORM) uniform _Params {
    PostProcessParams params;
} _postProcess;
#endif