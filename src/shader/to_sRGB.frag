#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/to_sRGB.h"
#include "common/finishing.glsl"
#include "common/tone_mapping.glsl"


void main()
{
    vec4 color = texture(i_image, i_uv);

    color.rgb = clamp(toneMap(color.rgb, _toneMapping.params.toneMapping), 0.0, 1.0);
    color.rgb = applyToneCurves(color.rgb);

    o_color.rgb = applyGrain(encodeSRGB(color.rgb), gl_FragCoord.xy);
    o_color.a = color.a;
}
