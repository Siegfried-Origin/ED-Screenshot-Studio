#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/to_HDR.h"


void main()
{
    o_color = texture(i_image, i_uv);
}