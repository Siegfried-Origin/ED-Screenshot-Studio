#ifndef DOF_COMMON_GLSL
#define DOF_COMMON_GLSL


// Signed circle of confusion radius (full resolution pixels) of a raw ZBuffer
// depth: > 0 behind the focus plane (background), < 0 in front of it
// (foreground).
//
// The ZBuffer holds d = near / distance (reversed projection with an infinite
// far plane). For a thin lens focused at distance zf, the CoC of an object at
// distance z is proportional to |1 / zf - 1 / z|, so it is linear in d:
//     coc = K * (1 - d / d_focus)
// The near plane distance is not needed. K is chosen so the far background
// (d = 0) gets the requested blur radius.
float circle_of_confusion(float depth, DepthOfFieldParams params)
{
    const float t = 1.f - depth / params.focusDepth;

    // Sharp range around the focus, the blur still reaches blurRadius at
    // infinity.
    const float blur = max(abs(t) - params.focusRange, 0.f) / (1.f - params.focusRange);

    return clamp(sign(t) * blur * params.blurRadius, -params.maxRadius, params.maxRadius);
}



// log2 of the depth of the sky (raw depth 0).
const float SKY_LOG_DEPTH = -126.f;


// log2 of a raw ZBuffer depth: the depth of the blurred edges is averaged in
// log space, where the near and the far objects have the same precision.
float log_depth(float depth)
{
    return (depth > 0.f) ? log2(depth) : SKY_LOG_DEPTH;
}


// How much an object at a log2 depth is another object than the one at a
// reference log2 depth: 0 for the same surface, 1 beyond a depth ratio of
// about 1.4. The masks see the depth of another object through the blurred
// edges.
float depth_edge(float logDepth, float referenceLogDepth)
{
    return smoothstep(0.1f, 0.5f, abs(logDepth - referenceLogDepth));
}



const float PI = 3.14159265358979f;


// Distance from the center to the border of the aperture in the given
// direction, for an aperture of radius 1: a regular polygon with one side per
// diaphragm blade, the blades bulging toward a disc with their curvature.
float aperture_radius(float angle, DepthOfFieldParams params)
{
    if (params.bladeCount < 3.f) {
        return 1.f;
    }

    const float sector = 2.f * PI / params.bladeCount;
    const float a = mod(angle - params.bladeRotation, sector) - 0.5f * sector;
    const float polygon = cos(0.5f * sector) / cos(a);

    return mix(polygon, 1.f, params.bladeCurvature);
}


#endif // DOF_COMMON_GLSL
