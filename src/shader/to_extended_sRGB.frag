#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/to_sRGB.h"
#include "common/finishing.glsl"
#include "common/tone_mapping.glsl"


// Same as to_sRGB.frag for a HDR display: the highlights go over the SDR white,
// up to the peak of the display. The encoded values follow the sRGB curve over
// 1 too.
void main()
{
    const float peak = _toneMapping.params.displayHeadroom;

    vec4 color = texture(i_image, i_uv);

    color.rgb = clamp(toneMapHDR(color.rgb, _toneMapping.params.toneMapping, peak), 0.0, peak);
    color.rgb = min(applyToneCurves(color.rgb), peak);

    o_color.rgb = applyGrain(encodeSRGB(color.rgb), gl_FragCoord.xy);
    o_color.a = color.a;
}
