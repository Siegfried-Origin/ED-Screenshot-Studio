#ifndef SHADER_BINDINGS_SMAA_EDGE_DETECTION_H
#define SHADER_BINDINGS_SMAA_EDGE_DETECTION_H


#define SET_IMAGE 0
#include <bindings/common/set_combined_image_sampler.h>

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif


#define SET_DEPTH 1
#include <bindings/common/set_combined_image_sampler.h>

#ifndef __cplusplus
layout(set = SET_DEPTH, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_depth;
#endif


#include <bindings/common/structs.h>

#define SET_PARAMS 2
#include <bindings/common/set_uniform_buffer.h>

#ifndef __cplusplus
layout(set = SET_PARAMS, binding = BINDING_UNIFORM) uniform _Params {
    SMAAParams params;
} _smaa;
#endif


#endif // SHADER_BINDINGS_SMAA_EDGE_DETECTION_H
