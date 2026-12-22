#ifndef SHADER_BINDINGS_DOF_MASKS_H
#define SHADER_BINDINGS_DOF_MASKS_H


// Inputs of the bokeh filter (see dof_gather.h), then the masks to blur.
#include "dof_gather.h"


#define SET_MASKS 6
#include "../common/set_uniform_buffer.h"

#ifndef __cplusplus
layout(set = SET_MASKS, binding = BINDING_UNIFORM) uniform _Masks {
    DepthOfFieldMasksParams params;
} _masks;
#endif


#define SET_BRUSH_MASKS 7
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_BRUSH_MASKS, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_brushMasks;
#endif


struct DepthOfFieldMasksGroup
{
    // First of the four channels to blur.
    int firstChannel;

    // Spacing of the rings of samples, relative to the one of the image:
    // larger for a preview.
    float ringSpacingScale;
};

#ifndef __cplusplus
layout(push_constant) uniform _PushConstants {
    DepthOfFieldMasksGroup params;
} _group;
#endif


#endif // SHADER_BINDINGS_DOF_MASKS_H
