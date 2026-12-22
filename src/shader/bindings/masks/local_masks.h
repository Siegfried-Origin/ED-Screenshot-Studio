#ifndef SHADER_BINDINGS_LOCAL_MASKS_H
#define SHADER_BINDINGS_LOCAL_MASKS_H


// Inputs of local_masks.glsl. The shader using it chooses the descriptor sets:
// SET_MASKS, SET_MASKS_ZBUFFER and SET_MASKS_BRUSH.

#include "../common/structs.h"


#include "../common/set_uniform_buffer.h"

#ifndef __cplusplus
layout(set = SET_MASKS, binding = BINDING_UNIFORM) uniform _LocalMasks {
    LocalMasksParams params;
} _localMasks;
#endif


#include "../common/set_combined_image_sampler.h"

// Images of the masks ZBuffer set: the ZBuffer, then the masks blurred by the
// depth of field (see LocalMasksParams::depthOfField).
#define LOCAL_MASKS_ZBUFFER_IMAGES (1 + DOF_BLURRED_MASKS_IMAGES)

#ifndef __cplusplus
layout(set = SET_MASKS_ZBUFFER, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_masksZbuffer[LOCAL_MASKS_ZBUFFER_IMAGES];
layout(set = SET_MASKS_BRUSH,   binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_brushMasks;
#endif


#endif // SHADER_BINDINGS_LOCAL_MASKS_H
