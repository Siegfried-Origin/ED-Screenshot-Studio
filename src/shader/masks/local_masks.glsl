#ifndef LOCAL_MASKS_GLSL
#define LOCAL_MASKS_GLSL

#include "common/zbuffer.glsl"
#include "masks/depth_range.glsl"


// Weights of the local masks, computed for each pixel from their description.
// Only the painted masks are read from an image (see BrushMasks). The shader
// must include bindings/masks/local_masks.h first.


// Part of the mask covered by a raw depth.
float depthCoverage(float depth, LocalMaskParams mask)
{
    return depthRangeCoverage(depth, mask.type, mask.shape);
}


float depthMask(vec2 position, LocalMaskParams mask)
{
    // Depth edges smoothed over the neighbors, as the sharp image.
    float coverage = 0.0;

    for (int i = 0; i < ZBUFFER_SAMPLES; ++i) {
        coverage += zbufferWeight(i) * depthCoverage(zbufferDepth(i_masksZbuffer, ivec2(position), i), mask);
    }

    // After the depth of field (see dof_composite.frag, alpha <= 0), the
    // mask is blurred with the image, so it follows the blurred objects:
    // only the sharp part of the pixel takes the mask of its own depth.
    const vec4 pixel = texelFetch(i_masksZbuffer, ivec2(position), 0);

    if (pixel.a <= 0.0 && mask.channel >= 0 && mask.channel < DOF_MASKS_MAX) {
        const vec4 blurred = vec4(
            unpackHalf2x16(floatBitsToUint(pixel.g)),
            unpackHalf2x16(floatBitsToUint(pixel.b))
        );

        coverage = blurred[mask.channel] + -pixel.a * coverage;
    }

    return coverage;
}


float linearMask(vec2 position, LocalMaskParams mask)
{
    const vec2 start = mask.geometry.xy;
    const vec2 axis  = mask.geometry.zw - start;

    return 1.0 - smoothstep(0.0, 1.0, dot(position - start, axis) / max(dot(axis, axis), 1e-6));
}


float radialMask(vec2 position, LocalMaskParams mask)
{
    const vec2 p = position - mask.geometry.xy;
    const vec2 q = vec2(
         mask.shape.x * p.x + mask.shape.y * p.y,
        -mask.shape.y * p.x + mask.shape.x * p.y
    );

    return 1.0 - smoothstep(1.0 - mask.shape.z, 1.0, length(q / mask.geometry.zw));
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

    return mix(weight, 1.0 - weight, mask.invert) * mask.amount;
}


#endif // LOCAL_MASKS_GLSL
