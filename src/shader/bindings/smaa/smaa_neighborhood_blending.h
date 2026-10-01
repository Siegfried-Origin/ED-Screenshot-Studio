#ifndef SHADER_BINDINGS_SMAA_NEIGHBORHOOD_BLENDING_H
#define SHADER_BINDINGS_SMAA_NEIGHBORHOOD_BLENDING_H


#define SET_IMAGE 0
#include <bindings/common/set_combined_image_sampler.h>

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif


#define SET_BLEND 1
#include <bindings/common/set_combined_image_sampler.h>

#ifndef __cplusplus
layout(set = SET_BLEND, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_blend;
#endif


#endif // SHADER_BINDINGS_SMAA_NEIGHBORHOOD_BLENDING_H
