#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/depth_fog.h"
#include "common/zbuffer.glsl"


// Light absorbed by the fog up to a raw depth: 1 - exp(-(z / z0)^falloff),
// the Beer-Lambert law when the falloff is 1. The raw depth is near / z, so
// that z / z0 = depth0 / depth.
float fogOpacity(float depth)
{
    if (depth <= 0.0) {
        return _fog.params.sky;
    }

    const float thickness = exp2(min(_fog.params.falloff * (_fog.params.log2Depth - log2(depth)), 8.0));

    return 1.0 - exp(-thickness);
}


void main()
{
    const ivec2 pixel = ivec2(gl_FragCoord.xy);

    float opacity = 0.0;

    for (int i = 0; i < ZBUFFER_SAMPLES; ++i) {
        opacity += zbufferWeight(i) * fogOpacity(zbufferDepth(i_zbuffer, pixel, i));
    }

    const vec4 color = texelFetch(i_image, pixel, 0);

    o_color = vec4(mix(color.rgb, _fog.params.color, _fog.params.amount * opacity), color.a);
}
