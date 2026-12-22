#ifndef ZBUFFER_GLSL
#define ZBUFFER_GLSL


// The ZBuffer has one depth per pixel, while the edges of the image are
// antialiased: a value computed from the depth is averaged over the 3 x 3
// neighborhood, with these weights, to follow them.
//
//     for (int i = 0; i < ZBUFFER_SAMPLES; ++i) {
//         sum += zbufferWeight(i) * f(zbufferDepth(i_zbuffer, pixel, i));
//     }

#define ZBUFFER_SAMPLES 9

ivec2 zbufferOffset(int i)
{
    return ivec2(i % 3, i / 3) - 1;
}


float zbufferWeight(int i)
{
    const ivec2 weight = 2 - abs(zbufferOffset(i));

    return float(weight.x * weight.y) / 16.0;
}


float zbufferDepth(sampler2D zbuffer, ivec2 pixel, int i)
{
    return texelFetch(zbuffer, clamp(pixel + zbufferOffset(i), ivec2(0), textureSize(zbuffer, 0) - 1), 0).r;
}


// log2 of the depth of the sky (raw depth 0).
const float SKY_LOG_DEPTH = -126.0;


// log2 of a raw depth, where the near and the far objects have the same
// precision (the depth of field compares the depths in log space).
float log_depth(float depth)
{
    return (depth > 0.0) ? log2(depth) : SKY_LOG_DEPTH;
}


#endif // ZBUFFER_GLSL
