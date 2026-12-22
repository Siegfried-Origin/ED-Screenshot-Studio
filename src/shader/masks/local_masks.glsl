#ifndef LOCAL_MASKS_GLSL
#define LOCAL_MASKS_GLSL

#include "common/zbuffer.glsl"
#include "masks/mask_shapes.glsl"


// Weights of the local masks, computed for each pixel from their description.
// Only the painted masks are read from an image (see BrushMasks). The shader
// must include bindings/masks/local_masks.h first.


float depthMask(vec2 position, LocalMaskParams mask)
{
    // Depth edges smoothed over the neighbors, as the sharp image.
    float coverage = 0.0;

    for (int i = 0; i < ZBUFFER_SAMPLES; ++i) {
        const float depth = zbufferDepth(i_masksZbuffer[0], ivec2(position), i);

        coverage += zbufferWeight(i) * depthRangeCoverage(log_depth(depth), mask);
    }

    return coverage;
}


// Weight of a mask blurred with the image by the depth of field, so it
// follows the blurred objects (see dof_masks.frag): only the sharp part of
// the pixel (see dof_composite.frag) takes the weight of its own position.
float blurredMask(vec2 position, LocalMaskParams mask, float weight)
{
    const vec2 size = vec2(textureSize(i_masksZbuffer[0], 0));
    const float sharp = texelFetch(i_masksZbuffer[0], ivec2(position), 0).g;

    // The blurred masks are at the processing resolution of the depth of
    // field, four per image.
    const int image = 1 + mask.blurredChannel / 4;
    const float blurred = texture(i_masksZbuffer[image], position / size)[mask.blurredChannel % 4];

    return blurred + sharp * weight;
}


// Weight, in [0, 1], of a mask at a position of the image (pixels).
float localMaskWeight(LocalMaskParams mask, vec2 position)
{
    float weight = 0.0;

    switch (mask.type) {
        case LOCAL_MASK_SPACE:
        case LOCAL_MASK_DEPTH:
            weight = depthMask(position, mask);
            break;

        case LOCAL_MASK_LINEAR:
            weight = linearMask(position, mask);
            break;

        case LOCAL_MASK_RADIAL:
            weight = radialMask(position, mask);
            break;

        case LOCAL_MASK_BRUSH:
            weight = texelFetch(i_brushMasks, ivec2(position), 0)[mask.channel];
            break;
    }

    if (_localMasks.params.depthOfField != 0 && mask.blurredChannel >= 0) {
        weight = blurredMask(position, mask, weight);
    }

    return mix(weight, 1.0 - weight, mask.invert) * mask.amount;
}


#endif // LOCAL_MASKS_GLSL
