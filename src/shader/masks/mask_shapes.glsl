#ifndef MASK_SHAPES_GLSL
#define MASK_SHAPES_GLSL

#include "common/zbuffer.glsl"


// Weights of the local masks computed from their description, without their
// inputs: shared by local_masks.glsl and by the depth of field, which blurs
// the masks with the image (see dof_masks.frag). The painted masks are read
// from an image instead (see BrushMasks).


// Part of a depth mask (LOCAL_MASK_DEPTH) or of the space mask
// (LOCAL_MASK_SPACE) covered by the log2 of a raw depth (see log_depth()).
// The depth range does not include the sky, which has its own mask.
float depthRangeCoverage(float logDepth, LocalMaskParams mask)
{
    const bool isSky = logDepth <= SKY_LOG_DEPTH;

    if (mask.type == LOCAL_MASK_SPACE) {
        return isSky ? 1.0 : 0.0;
    }

    if (isSky) {
        return 0.0;
    }

    const float feather = mask.shape.z;

    return smoothstep(mask.shape.x - feather, mask.shape.x, logDepth)
         * (1.0 - smoothstep(mask.shape.y, mask.shape.y + feather, logDepth));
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


#endif // MASK_SHAPES_GLSL
