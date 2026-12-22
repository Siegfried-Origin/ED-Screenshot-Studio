#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/cutout/cutout_mask.h"
#include "masks/local_masks.glsl"


// Combines the local masks, in their order, into the part of the image to keep.
void main()
{
    const int count = _localMasks.params.count;

    // A cutout starting by removing something starts from the whole image.
    const bool empty = count > 0 && _localMasks.params.masks[0].cutout == CUTOUT_ADD;

    float coverage = empty ? 0.0 : 1.0;

    for (int i = 0; i < count; ++i) {
        const LocalMaskParams mask = _localMasks.params.masks[i];
        const float weight = localMaskWeight(mask, gl_FragCoord.xy);

        switch (mask.cutout) {
            case CUTOUT_ADD:
                // Two masks sharing an edge leave no seam between them.
                coverage = min(coverage + weight, 1.0);
                break;

            case CUTOUT_SUBTRACT:
                coverage *= 1.0 - weight;
                break;

            case CUTOUT_INTERSECT:
                coverage *= weight;
                break;
        }
    }

    o_color = vec4(coverage, 0.0, 0.0, 0.0);
}
