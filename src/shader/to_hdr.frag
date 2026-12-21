#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/to_HDR.h"
#include "common/finishing.glsl"


void main()
{
    o_color = texture(i_image, i_uv);

    o_color.rgb = applyToneCurves(o_color.rgb);

    // The grain is relative to the encoded values
    if (_finishing.params.grainAmount > 0.0) {
        o_color.rgb = decodeSRGB(applyGrain(encodeSRGB(o_color.rgb), gl_FragCoord.xy));
    }
}
