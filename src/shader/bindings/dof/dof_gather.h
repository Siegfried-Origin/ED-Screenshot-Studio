#ifndef SHADER_BINDINGS_DOF_GATHER_H
#define SHADER_BINDINGS_DOF_GATHER_H


#include "../common/structs.h"


#define SET_IMAGE 0
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif


#define SET_TILES 1
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_TILES, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_tiles;
#endif


#define SET_PARAMS 2
#include "../common/set_uniform_buffer.h"

#ifndef __cplusplus
layout(set = SET_PARAMS, binding = BINDING_UNIFORM) uniform _Params {
    DepthOfFieldParams params;
} _dof;
#endif


// Sampling pattern: concentric rings of 8, 16, 24... samples (uniform
// density), as many rings as needed to keep them DOF_RING_SPACING pixels
// apart, up to DOF_MAX_RINGS.
#define DOF_RING_SPACING    2.0
#define DOF_MAX_RINGS       16

// Layered mode: number of CoC layers, from the nearest (index 0) to the
// farthest. The middle layer is in focus.
#define DOF_LAYER_COUNT     17


#endif // SHADER_BINDINGS_DOF_GATHER_H
