#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/to_sRGB.h"
#include "common/tone_mapping.glsl"


float gamma_channel(float channel)
{
    if (channel <= 0.0031308) {
        return 12.92 * channel;
    } else {
        return 1.055 * pow(channel, 1.0 / 2.4) - 0.055;
    }
}


void main()
{
    vec4 color = texture(i_image, i_uv);

    color.rgb = clamp(toneMap(color.rgb, _toneMapping.params.toneMapping), 0.0, 1.0);

    o_color.rgb = vec3(
        gamma_channel(color.r),
        gamma_channel(color.g),
        gamma_channel(color.b)
    );

    o_color.a = color.a;
}