#ifndef SHADER_BINDINGS_STANDARD_ADJUSTMENTS_H
#define SHADER_BINDINGS_STANDARD_ADJUSTMENTS_H


#include "common/structs.h"

#define SET_IMAGE 0
#include "common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif

#define SET_LAYERS 1
#include "common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_LAYERS, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_layers;
#endif

#define SET_PARAMS 2
#include "common/set_uniform_buffer.h"

#ifndef __cplusplus
layout(set = SET_PARAMS, binding = BINDING_UNIFORM) uniform _Params {
    StandardAdjustmentsParams params;
} _standardAdjustments;
#endif

#define SET_MASKS 3
#define SET_MASKS_ZBUFFER 4
#define SET_MASKS_BRUSH 5
#include "masks/local_masks.h"


#endif // SHADER_BINDINGS_STANDARD_ADJUSTMENTS_H