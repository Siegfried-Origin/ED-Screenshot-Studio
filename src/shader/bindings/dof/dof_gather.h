#ifndef SHADER_BINDINGS_DOF_GATHER_H
#define SHADER_BINDINGS_DOF_GATHER_H


#include "../common/structs.h"


#define SET_IMAGE 0
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif


#define SET_DEPTH 1
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_DEPTH, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_depth;
#endif


#define SET_TILES 2
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_TILES, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_tiles;
#endif


#define SET_PARAMS 3
#include "../common/set_uniform_buffer.h"

#ifndef __cplusplus
layout(set = SET_PARAMS, binding = BINDING_UNIFORM) uniform _Params {
    DepthOfFieldParams params;
} _dof;
#endif


#define SET_BACKGROUND 4
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_BACKGROUND, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_background;
#endif


#define SET_BACKGROUND_DEPTH 5
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_BACKGROUND_DEPTH, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_backgroundDepth;
#endif


// Largest number of CoC layers (see DepthOfFieldParams::layerCount).
#define DOF_MAX_LAYER_COUNT 33


#endif // SHADER_BINDINGS_DOF_GATHER_H
