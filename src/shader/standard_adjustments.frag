#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/standard_adjustments.h"

const float Yg = 0.18;


vec3 applyContrast(float e, float Y, vec3 color, float contrast)
{
    const float ep = e * exp2(contrast);
    const float Y2 = Yg * exp2(ep);

    return color * (Y2 / max(Y, 1e-6));
}


vec3 applyHighlights(float e, float Y, vec3 color, float highlights)
{
    const float highlightMask = smoothstep(0.3, 4.0, e);

    const float ep = e + highlights * 2.0 * highlightMask;
    const float Y2 = Yg * exp2(ep);

    return color * (Y2 / max(Y, 1e-6));
}


vec3 applyShadows(float e, float Y, vec3 color, float shadows)
{
    const float shadowMask = 1.0 - smoothstep(-4.0, -0.3, e);

    const float ep = e + shadows * 2.0 * shadowMask;
    const float Y2 = Yg * exp2(ep);

    return color * (Y2 / max(Y, 1e-6));
}


void main()
{
    o_color.rgb = texture(i_image, i_uv).rgb;

    const float Y = dot(o_color.rgb, vec3(
        0.2126,
        0.7152,
        0.0722
    ));

    const float e = log2(max(Y, 1e-6) / Yg);

    o_color.rgb = applyHighlights   (e, Y, o_color.rgb, _standardAdjustments.params.highlights);
    o_color.rgb = applyShadows      (e, Y, o_color.rgb, _standardAdjustments.params.shadows);
    o_color.rgb = applyContrast     (e, Y, o_color.rgb, _standardAdjustments.params.contrast);

    o_color.rgb = pow(o_color.rgb, vec3(1.0 / _standardAdjustments.params.gamma));

    o_color.a = 1.0;
}