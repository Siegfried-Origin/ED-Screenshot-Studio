#ifndef SHADER_BINDINGS_SMAA_BLENDING_WEIGHT_H
#define SHADER_BINDINGS_SMAA_BLENDING_WEIGHT_H


#define SET_EDGES 0
#include <bindings/common/set_combined_image_sampler.h>

#ifndef __cplusplus
layout(set = SET_EDGES, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_edges;
#endif


#define SET_AREA 1
#include <bindings/common/set_combined_image_sampler.h>

#ifndef __cplusplus
layout(set = SET_AREA, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_area;
#endif


#define SET_SEARCH 2
#include <bindings/common/set_combined_image_sampler.h>

#ifndef __cplusplus
layout(set = SET_SEARCH, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_search;
#endif


#endif // SHADER_BINDINGS_SMAA_BLENDING_WEIGHT_H
