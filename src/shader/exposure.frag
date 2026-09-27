#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/exposure.h"

void main()
{
    o_color.rgb = texture(i_image, i_uv).rgb;

    o_color.rgb = pow(2., _exposure.params.exposure) * o_color.rgb;

    o_color.a = 1.0;
}