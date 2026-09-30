#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/mix.h"


void main()
{
    o_color = mix(texture(i_image_a, i_uv), texture(i_image_b, i_uv), _mix.params.mixFactor);
}