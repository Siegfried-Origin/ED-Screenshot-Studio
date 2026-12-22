#ifndef LOCAL_MASKS_GLSL
#define LOCAL_MASKS_GLSL

#include "common/zbuffer.glsl"


// Weights of the local masks, computed for each pixel from their description.
// Only the painted masks are read from an image (see BrushMasks). The shader
// must include bindings/masks/local_masks.h first.


// Part of the mask covered by a raw depth. The depth range does not include
// the sky, which has its own mask.
float depthCoverage(float depth, LocalMaskParams mask)
{
    if (mask.type == LOCAL_MASK_SPACE) {
        return (depth <= 0.0) ? 1.0 : 0.0;
    }

    if (depth <= 0.0) {
        return 0.0;
    }

    const float d       = log2(depth);
    const float feather = mask.shape.z;

    return smoothstep(mask.shape.x - feather, mask.shape.x, d)
         * (1.0 - smoothstep(mask.shape.y, mask.shape.y + feather, d));
}


float depthMask(vec2 position, LocalMaskParams mask)
{
    const vec4 pixel = texelFetch(i_masksZbuffer, ivec2(position), 0);

    // Depth edges smoothed over the neighbors, as the sharp image.
    float coverage = 0.0;

    for (int i = 0; i < ZBUFFER_SAMPLES; ++i) {
        coverage += zbufferWeight(i) * depthCoverage(zbufferDepth(i_masksZbuffer, ivec2(position), i), mask);
    }

    // After the depth of field (see dof_composite.frag, alpha <= 0), only the
    // sharp part of the pixel has these edges, and the ZBuffer also has the
    // blurred edges of the objects over the pixel: on their coverage, the
    // mask follows their depth instead of the pixel's, so the edges are not
    // adjusted as what is around them.
    if (pixel.a <= 0.0) {
        coverage = mix(depthCoverage(pixel.r, mask), coverage, -pixel.a);

        if (pixel.b > 0.0) {
            const float edgesDepth = (pixel.g <= SKY_LOG_DEPTH) ? 0.0 : exp2(pixel.g);

            coverage = mix(coverage, depthCoverage(edgesDepth, mask), pixel.b);
        }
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
