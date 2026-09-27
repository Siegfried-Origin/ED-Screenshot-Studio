#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/standard_adjustments.h"

void main()
{
    o_color.rgb = texture(i_image, i_uv).rgb;

    o_color.rgb = pow(o_color.rgb, vec3(1.0 / _standardAdjustments.params.gamma));

    o_color.a = 1.0;
}