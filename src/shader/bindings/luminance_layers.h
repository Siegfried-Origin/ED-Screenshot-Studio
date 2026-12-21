#ifndef SHADER_BINDINGS_LUMINANCE_LAYERS_H
#define SHADER_BINDINGS_LUMINANCE_LAYERS_H


#include "common/structs.h"

#define SET_IMAGE 0
#include "common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif


#endif // SHADER_BINDINGS_LUMINANCE_LAYERS_H
