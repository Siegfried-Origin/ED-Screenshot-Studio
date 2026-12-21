#ifndef SHADER_BINDINGS_DOF_COMPOSITE_H
#define SHADER_BINDINGS_DOF_COMPOSITE_H


#include "../common/structs.h"


#define SET_IMAGE 0
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif


#define SET_ZBUFFER 1
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_ZBUFFER, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_zbuffer;
#endif


#define SET_BACKGROUND 2
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_BACKGROUND, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_background;
#endif


#define SET_FOREGROUND 3
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_FOREGROUND, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_foreground;
#endif


#define SET_SCATTER 4
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_SCATTER, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_scatter;
#endif


#define SET_PARAMS 5
#include "../common/set_uniform_buffer.h"

#ifndef __cplusplus
layout(set = SET_PARAMS, binding = BINDING_UNIFORM) uniform _Params {
    DepthOfFieldParams params;
} _dof;
#endif


#endif // SHADER_BINDINGS_DOF_COMPOSITE_H
