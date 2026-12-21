#version 450 core

layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_highlight;

#include "bindings/dof/dof_prepare.h"
#include "dof/dof_common.glsl"


// Downscales the image to the processing resolution and computes the circle
// of confusion of each output pixel.
//
// Hybrid mode: the bright highlights (a star on the sky, a light) are taken
// out of the color, to be scattered as sprites of the aperture shape. The
// gather would otherwise only catch them on a few of its samples.
// Layered mode: the color is prefiltered over 2x2 output pixels instead, so
// every sample of the gather catches the small highlights.
//
// Output:
// - o_color: rgb = color, a = signed CoC in processing resolution pixels.
// - o_highlight: rgb = highlight taken out of the color, a = signed CoC.


// A pixel is a highlight when it is this much brighter than its surroundings.
const float HIGHLIGHT_RATIO = 4.f;

// Highlights with a smaller CoC (processing resolution pixels) are gathered.
const float HIGHLIGHT_MIN_COC = 2.f;


float luminance(vec3 color)
{
    return dot(color, vec3(0.2126f, 0.7152f, 0.0722f));
}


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
    const bool layered = _dof.params.layered > 0.5f;

    const int downscale = int(_dof.params.downscale);
    const ivec2 fullSize = textureSize(i_zbuffer, 0);
    const ivec2 origin = ivec2(gl_FragCoord.xy) * downscale;

    // Circle of confusion, over the pixels covered by this output pixel.
    float cocSum = 0.f;
    float cocMin = 0.f;

    for (int y = 0; y < downscale; y++) {
        for (int x = 0; x < downscale; x++) {
            const ivec2 p = min(origin + ivec2(x, y), fullSize - 1);
            const float coc = circle_of_confusion(texelFetch(i_zbuffer, p, 0).r, _dof.params);

            cocSum += coc;
            cocMin  = min(cocMin, coc);
        }
    }

    // The foreground has priority: a blurry foreground pixel must spread
    // over the sharper pixels around it, even when it covers only a part of
    // the output pixel.
    const float coc = ((cocMin < 0.f) ? cocMin : cocSum / float(downscale * downscale)) / _dof.params.downscale;

    vec3 color;
    vec3 highlight = vec3(0.f);

    if (layered) {
        const int halfDownscale = downscale / 2;

        color = average_color(origin, -halfDownscale, downscale + halfDownscale);
    }
    else {
        color = average_color(origin, 0, downscale);

        if (abs(coc) >= HIGHLIGHT_MIN_COC) {
            // Surroundings: 4x4 output pixels centered on this one.
            const vec3 surroundings = average_color(origin, -downscale - downscale / 2, 2 * downscale + downscale / 2);

            if (luminance(color) > HIGHLIGHT_RATIO * luminance(surroundings)) {
                highlight = max(color - surroundings, vec3(0.f));
                color -= highlight;
            }
        }
    }

    o_color = vec4(color, coc);
    o_highlight = vec4(highlight, coc);
}
