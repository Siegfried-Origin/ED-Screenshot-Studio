#ifndef DEPTH_RANGE_GLSL
#define DEPTH_RANGE_GLSL


// Part of a depth mask (LOCAL_MASK_DEPTH) or of the space mask
// (LOCAL_MASK_SPACE) covered by a raw depth. The depth range does not include
// the sky, which has its own mask. shape: log2 of the far and near ends of
// the range, and width of the transition out of it (see LocalMaskParams).
float depthRangeCoverage(float depth, int type, vec4 shape)
{
    if (type == LOCAL_MASK_SPACE) {
        return (depth <= 0.0) ? 1.0 : 0.0;
    }

    if (depth <= 0.0) {
        return 0.0;
    }

    const float d       = log2(depth);
    const float feather = shape.z;

    return smoothstep(shape.x - feather, shape.x, d)
         * (1.0 - smoothstep(shape.y, shape.y + feather, d));
}


#endif // DEPTH_RANGE_GLSL
