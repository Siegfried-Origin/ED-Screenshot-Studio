#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/standard_adjustments.h"

const float Yg = 0.18;


float calc_Y(vec3 color)
{
    return dot(color, vec3(
        0.2126,
        0.7152,
        0.0722
    ));
}


float calc_e(float Y)
{
    return log2(max(Y, 1e-6) / Yg);
}


vec3 applyContrast(vec3 color, float contrast)
{
    float Y = calc_Y(color);
    float e = calc_e(Y);

    e *= exp2(contrast);
    const float Y2 = Yg * exp2(e);

    return color * (Y2 / max(Y, 1e-6));
}


vec3 applyHighlights(vec3 color, float highlights)
{
    float Y = calc_Y(color);
    float e = calc_e(Y);

    const float highlightMask = smoothstep(0.3, 4.0, e);

    e += highlights * 2.0 * highlightMask;
    const float Y2 = Yg * exp2(e);

    return color * (Y2 / max(Y, 1e-6));
}


vec3 applyShadows(vec3 color, float shadows)
{
    float Y = calc_Y(color);
    float e = calc_e(Y);

    const float shadowMask = 1.0 - smoothstep(-4.0, -0.3, e);

    e += shadows * 2.0 * shadowMask;
    const float Y2 = Yg * exp2(e);

    return color * (Y2 / max(Y, 1e-6));
}


/*
vec3 applyWhite(vec3 color, float white)
{
    float Y, e;
    computeYe(color, Y, e);

    float whiteMask = smoothstep(2.0, 5.0, e);
    e += white * 0.5 * whiteMask;

    const float Y2 = Yg * exp2(e);
    return color * (Y2 / max(Y, 1e-6));
}


vec3 applyBlack(vec3 color, float black)
{
    float Y, e;
    computeYe(color, Y, e);

    float blackMask = 1.f - smoothstep(-8.0, -3.0, e);
    e += black * 0.5 * blackMask;

    const float Y2 = Yg * exp2(e);
    return color * (Y2 / max(Y, 1e-6));
}
*/


vec3 applyBlackWhite(vec3 color, float black, float white)
{
    return (color + vec3(black)) / (white - black);
}


vec3 applyVibrance(vec3 color, float vibrance)
{
    float Y = calc_Y(color);
    float e = calc_e(Y);

    float maxC = max(max(color.r, color.g), color.b);
    float minC = min(min(color.r, color.g), color.b);

    float chrominance = maxC - minC;
    float sat = chrominance / max(Y, 1e-6);
    sat = clamp(sat, 0.f, 1.f);

    float mask = 1.f - sat;
    //mask *= mask;

    float vibranceFactor = 1.f + vibrance * mask;

    return mix(vec3(Y), color, vibranceFactor);
}


vec3 applySaturation(vec3 color, float saturation)
{
    float Y = calc_Y(color);
    float e = calc_e(Y);

    float s = 1.f + saturation;

    return mix(vec3(Y), color, s);
}


vec3 applyClarity(vec3 color, float Yblur, float clarity)
{
    float Y = calc_Y(color);
    float e = calc_e(Y);

    float detail = log2(max(Y, 1e-6) / max(Yblur, 1e-6));
    float midMask = exp(-0.5 * pow(e / 2.0, 2.0));
    
    float e2 = e + detail * clarity * midMask;
    float Y2 = Yg * exp2(e2);

    return color * (Y2 / max(Y, 1e-6));
}


void main()
{
    o_color.rgb = texture(i_image, i_uv).rgb;

    o_color.rgb = applyBlackWhite   (o_color.rgb, _standardAdjustments.params.black, _standardAdjustments.params.white);

    o_color.rgb = applyHighlights   (o_color.rgb, _standardAdjustments.params.highlights);
    o_color.rgb = applyShadows      (o_color.rgb, _standardAdjustments.params.shadows);
    o_color.rgb = applyContrast     (o_color.rgb, _standardAdjustments.params.contrast);

    // TODO: could be optimzed with mipmapping
    vec2 texelSize = 1.0 / textureSize(i_image, 0);

    int sample_size = 5;
    float weight = 0.0;
    float Yblur = 0.0;

    for (int s = -sample_size; s <= sample_size; ++s) {
        for (int t = -sample_size; t <= sample_size; ++t) {
            float d = length(vec2(float(s), float(t)));
            float w = exp(-0.5 * pow(d / 2.0, 2.0));

            Yblur += calc_Y(texture(i_image, i_uv + vec2(s, t) * texelSize).rgb) * w;
            weight += w;
        }
    }

    Yblur /= weight;

    o_color.rgb = applyClarity      (o_color.rgb, Yblur, _standardAdjustments.params.clarity);

    o_color.rgb = applyVibrance     (o_color.rgb, _standardAdjustments.params.vibrance);
    o_color.rgb = applySaturation   (o_color.rgb, _standardAdjustments.params.saturation);

    o_color.rgb = pow(o_color.rgb, vec3(1.0 / _standardAdjustments.params.gamma));

    o_color.a = 1.0;
}