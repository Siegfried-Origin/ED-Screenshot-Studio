#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/standard_adjustments.h"
#include "common/color_transform.glsl"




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


vec3 applyBlackWhite(vec3 color, float black, float white)
{
    return (color + vec3(black)) / (white - black);
}


vec3 applySaturation(vec3 rgb, float saturation)
{
    float Y = calc_Y(rgb);

    vec3 lab = linearSRGBToOKLab(rgb);

    float C = length(lab.yz);

    if (C < EPS) {
        return rgb;
    }

    float scale = max(0.0, 1.0 + saturation);

    lab.yz *= scale;

    vec3 result = okLabToLinearSRGB(lab);

    // OKLab L is NOT physical luminance Y.
    // Restore the original linear-light Y.
    float Y2 = calc_Y(result);

    if (abs(Y2) > EPS) {
        result *= Y / Y2;
    }

    return result;
}


vec3 applyVibrance(vec3 rgb, float vibrance)
{
    float Y = calc_Y(rgb);
    vec3 lab = linearSRGBToOKLab(rgb);

    float C = length(lab.yz);

    if (C < EPS) {
        return rgb;
    }

    float L = max(lab.x, EPS);

    // Colorfulness relative to lightness.
    float chromaRatio = C / L;

    // Strong effect on weakly saturated colors,
    // progressively protect already saturated colors.
    float mask = 1.0 - smoothstep(
        0.05,
        0.35,
        chromaRatio
    );

    mask *= mask;

    float scale = max(
        0.0,
        1.0 + vibrance * mask
    );

    lab.yz *= scale;

    vec3 result = okLabToLinearSRGB(lab);

    // Preserve physical luminance.
    float Y2 = calc_Y(result);

    if (abs(Y2) > EPS) {
        result *= Y / Y2;
    }

    return result;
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