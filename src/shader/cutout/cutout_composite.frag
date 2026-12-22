#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/cutout/cutout_composite.h"
#include "cutout/cutout_layers.glsl"


// Draws the subject over the rest of the image. The color is not multiplied by
// the alpha, which is the opacity of all the layers, including the ones added by
// cutout_underlay.frag.

const int EDGE_RADIUS = 2;


// Color of the subject without the one of the background. The pixels on its
// edges mix both: they would draw a dark or a bright line around the subject
// once on another background. They take the color of the nearby pixels, mostly
// of the ones inside of the subject.
vec3 subjectColor(ivec2 pixel, vec3 color, float coverage)
{
    if (coverage >= 1.0) {
        return color;
    }

    const ivec2 last = textureSize(i_image, 0) - 1;

    vec3 sum = vec3(0.0);
    float weights = 0.0;

    for (int y = -EDGE_RADIUS; y <= EDGE_RADIUS; ++y) {
        for (int x = -EDGE_RADIUS; x <= EDGE_RADIUS; ++x) {
            const ivec2 position = clamp(pixel + ivec2(x, y), ivec2(0), last);

            const float inside = texelFetch(i_coverage, position, 0).r;
            const float weight = inside * inside * inside * inside / float(1 + x * x + y * y);

            sum += weight * texelFetch(i_image, position, 0).rgb;
            weights += weight;
        }
    }

    // Parts thinner than the edges have no inside: their own color is the best
    // one.
    return mix(color, sum / max(weights, 1e-6), smoothstep(0.0, 0.25, weights));
}


void main()
{
    const ivec2 pixel = ivec2(gl_FragCoord.xy);

    const vec3 color    = texelFetch(i_image, pixel, 0).rgb;
    const vec2 coverage = texelFetch(i_coverage, pixel, 0).rg;

    const CutoutLayers layers = cutoutLayers(coverage, _cutout.params);
    const vec3 subject = subjectColor(pixel, color, coverage.x);

    const float drawn = layers.subject + layers.rest;

    // Without any of the two layers, the color cannot be seen. The one of the
    // subject avoids a dark fringe when the image is filtered.
    o_color.rgb = (drawn > 0.0) ? (layers.subject * subject + layers.rest * color) / drawn : subject;
    o_color.a = cutoutOpacity(layers);
}
