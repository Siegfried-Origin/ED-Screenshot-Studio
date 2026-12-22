#version 450 core

layout(location = 0) out vec4 o_color;
layout(location = 1) out float o_depth;

#include "bindings/dof/dof_prepare.h"
#include "dof/dof_common.glsl"


// Downscales the image to the processing resolution and computes the circle
// of confusion of each output pixel.
//
// The color is prefiltered over the spacing of the gather samples, so every
// sample catches the small highlights (a star on the sky, a light) instead
// of a few of them, which would show as dotted bokeh.
//
// Output:
// - o_color: rgb = color, a = signed CoC in processing resolution pixels.
// - o_depth: log2 of the raw depth that goes with the CoC.


// log2 of the depth of the sky (raw depth 0).
const float SKY_LOG_DEPTH = -126.f;


// Average color of the full resolution pixels in [origin + from, origin + to).
vec3 average_color(ivec2 origin, int from, int to)
{
    const ivec2 fullSize = textureSize(i_image, 0);

    vec3 color = vec3(0.f);

    for (int y = from; y < to; y++) {
        for (int x = from; x < to; x++) {
            color += texelFetch(i_image, clamp(origin + ivec2(x, y), ivec2(0), fullSize - 1), 0).rgb;
        }
    }

    return color / float((to - from) * (to - from));
}


void main()
{
    const int downscale = int(_dof.params.downscale);
    const ivec2 fullSize = textureSize(i_zbuffer, 0);
    const ivec2 origin = ivec2(gl_FragCoord.xy) * downscale;

    // Circle of confusion, over the pixels covered by this output pixel.
    float cocSum = 0.f;
    float cocMin = 0.f;
    float depthSum = 0.f;
    float depthMin = 0.f;

    for (int y = 0; y < downscale; y++) {
        for (int x = 0; x < downscale; x++) {
            const ivec2 p = min(origin + ivec2(x, y), fullSize - 1);
            const float depth = texelFetch(i_zbuffer, p, 0).r;
            const float coc = circle_of_confusion(depth, _dof.params);

            cocSum   += coc;
            depthSum += depth;

            if (coc < cocMin) {
                cocMin   = coc;
                depthMin = depth;
            }
        }
    }

    const float nPixels = float(downscale * downscale);

    // The foreground has priority: a blurry foreground pixel must spread
    // over the sharper pixels around it, even when it covers only a part of
    // the output pixel.
    const bool foreground = cocMin < 0.f;
    const float coc   = (foreground ? cocMin   : cocSum / nPixels) / _dof.params.downscale;
    const float depth =  foreground ? depthMin : depthSum / nPixels;

    // Prefilter: as wide as the ring spacing, centered on this output pixel.
    const int size = max(int(ceil(_dof.params.ringSpacing * _dof.params.downscale)), downscale);
    const int from = (downscale - size) / 2;

    o_color = vec4(average_color(origin, from, from + size), coc);
    o_depth = (depth > 0.f) ? log2(depth) : SKY_LOG_DEPTH;
}
