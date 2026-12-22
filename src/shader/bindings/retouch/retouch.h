#ifndef SHADER_BINDINGS_RETOUCH_H
#define SHADER_BINDINGS_RETOUCH_H


#include "../common/structs.h"

// A workgroup covers RETOUCH_GROUP_SIZE x RETOUCH_GROUP_SIZE pixels.
#define RETOUCH_GROUP_SIZE  8

// Passes, see retouch.comp.
#define RETOUCH_PASS_DIFFERENCES    0
#define RETOUCH_PASS_DOWNSCALE      1
#define RETOUCH_PASS_UPSCALE        2
#define RETOUCH_PASS_COMPOSITE      3


struct RetouchParams
{
    // Region of the image around the spot, in pixels: origin and size.
    ivec2 origin;
    ivec2 size;

    // From the spot to the copied pixels.
    ivec2 sourceOffset;

    // Sizes of the level of the pyramid to process and of the next one, half
    // of it.
    ivec2 fineSize;
    ivec2 coarseSize;

    // First elements, in the pyramid buffer, of these levels: known
    // differences, and interpolated ones. -1 when there is no such level.
    int fineKnown;
    int coarseKnown;
    int fineResult;
    int coarseResult;

    // One of the RETOUCH_PASS_* values.
    int pass;

    // Not 0 to match the colors around the spot.
    int heal;
};


// Image before this spot.
#define SET_IMAGE 0
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif


// Opacity of the spot.
#define SET_MASK 1
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_MASK, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_mask;
#endif


#define SET_RETOUCHED 2
#include "../common/set_storage_image.h"

#ifndef __cplusplus
layout(set = SET_RETOUCHED, binding = BINDING_STORAGE_IMAGE, rgba16f) uniform writeonly image2D o_target;
#endif


// Pyramids of the differences: color and weight.
#define SET_PYRAMID 3
#include "../common/set_storage_buffer.h"

#ifndef __cplusplus
layout(set = SET_PYRAMID, binding = BINDING_STORAGE) buffer _Pyramid {
    vec4 texels[];
} b_pyramid;
#endif


#ifndef __cplusplus
layout(push_constant) uniform _Params {
    RetouchParams params;
} _retouch;
#endif


#endif // SHADER_BINDINGS_RETOUCH_H
