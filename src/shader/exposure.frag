#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/exposure.h"

void main()
{
    vec4 render = texture(i_image, i_uv);

    o_color.rgb = pow(vec3(2.), _postProcess.params.exposure.rgb) * render.rgb;
    o_color.a = render.a;
}