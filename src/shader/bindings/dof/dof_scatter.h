#ifndef SHADER_BINDINGS_DOF_SCATTER_H
#define SHADER_BINDINGS_DOF_SCATTER_H


#include "../common/structs.h"


#define SET_HIGHLIGHTS 0
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_HIGHLIGHTS, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_highlights;
#endif


#define SET_IMAGE 1
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif


#define SET_FOREGROUND 2
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_FOREGROUND, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_foreground;
#endif


#define SET_PARAMS 3
#include "../common/set_uniform_buffer.h"

#ifndef __cplusplus
layout(set = SET_PARAMS, binding = BINDING_UNIFORM) uniform _Params {
    DepthOfFieldParams params;
} _dof;
#endif


#endif // SHADER_BINDINGS_DOF_SCATTER_H
