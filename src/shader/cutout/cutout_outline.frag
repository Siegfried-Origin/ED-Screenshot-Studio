#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/cutout/cutout_outline.h"


// Outline of the subject: the pixels closer to it than the width of the
// outline. The exact distance is found in two passes, for a cost proportional
// to the width: along the rows, then along the columns.

// Distance when there is no subject around, a value stored exactly as a half
// float.
const float FAR = 4096.0;


void main()
{
    const ivec2 pixel = ivec2(gl_FragCoord.xy);
    const ivec2 size  = textureSize(i_coverage, 0);

    const bool vertical = _outline.params.vertical != 0;
    const ivec2 axis = vertical ? ivec2(0, 1) : ivec2(1, 0);

    const float width = _cutout.params.outlineWidth;
    const int radius = int(ceil(width)) + 1;

    const float coverage = texelFetch(i_coverage, pixel, 0).r;

    float nearest = FAR;

    for (int i = -radius; i <= radius; ++i) {
        const ivec2 position = pixel + i * axis;

        if (any(lessThan(position, ivec2(0))) || any(greaterThanEqual(position, size))) {
            continue;
        }

        const vec2 value = texelFetch(i_coverage, position, 0).rg;

        if (vertical) {
            nearest = min(nearest, length(vec2(value.g, float(i))));
        }
        else if (value.r >= 0.5) {
            nearest = min(nearest, abs(float(i)));
        }
    }

    // The outline also fills the soft edge of the subject, below it.
    const float outline = clamp(width - nearest + 0.5, 0.0, 1.0);

    o_color = vec4(coverage, vertical ? outline : nearest, 0.0, 0.0);
}
