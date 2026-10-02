#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/standard_adjustments.h"
#include "common/color_transform.glsl"


// All tonal operations work on luminance in log2 exposure space (stops relative
// to middle grey Yg) and are applied to RGB as a ratio, so hue and saturation
// are preserved and the image stays scene-referred (HDR).


vec3 scaleToLuminance(vec3 color, float Y, float Y2)
{
    return color * (Y2 / max(Y, 1e-6));
}


// Keep colors inside the RGB gamut (no negative channels) by desaturating
// toward the achromatic axis at constant luminance, preserving hue.
vec3 gamutCompress(vec3 rgb)
{
    float Y = max(calc_Y(rgb), 0.0);
    float m = min(rgb.r, min(rgb.g, rgb.b));

    if (m < 0.0) {
        float t = Y / max(Y - m, 1e-6);
        rgb = vec3(Y) + (rgb - vec3(Y)) * t;
    }

    return max(rgb, vec3(0.0));
}


// Edge-aware (bilateral) base layer of the source, in log2 luminance.
// Large spatial support for clarity / local tone, range weighting avoids halos.
float computeLogBase(float eCenter)
{
    const int   RADIUS  = 6;
    const float STEP    = 3.0;          // pixels between taps (bilinear filtered)
    const float SIGMA_S = 8.0;          // pixels
    const float SIGMA_R = 1.0;          // stops

    vec2 texelSize = 1.0 / vec2(textureSize(i_image, 0));

    float sum    = 0.0;
    float weight = 0.0;

    for (int s = -RADIUS; s <= RADIUS; ++s) {
        for (int t = -RADIUS; t <= RADIUS; ++t) {
            vec2  offset = vec2(float(s), float(t)) * STEP;
            float d2     = dot(offset, offset);

            vec3  c  = max(texture(i_image, i_uv + offset * texelSize).rgb, vec3(0.0));
            float e  = calc_e(calc_Y(c));
            float de = e - eCenter;

            float w = exp(-d2 / (2.0 * SIGMA_S * SIGMA_S))
                    * exp(-(de * de) / (2.0 * SIGMA_R * SIGMA_R));

            sum    += e * w;
            weight += w;
        }
    }

    return sum / max(weight, 1e-6);
}


// Chroma scaling in OKLab with physical luminance restored and gamut compression.
vec3 scaleChroma(vec3 rgb, vec3 lab, float scale)
{
    float Y = calc_Y(rgb);

    lab.yz *= max(scale, 0.0);
    vec3 result = gamutCompress(okLabToLinearSRGB(lab));

    return scaleToLuminance(result, calc_Y(result), Y);
}


vec3 applySaturation(vec3 rgb, float saturation)
{
    if (abs(saturation) < 1e-5 || calc_Y(rgb) < 1e-6) {
        return rgb;
    }

    vec3 lab = linearSRGBToOKLab(rgb);
    return scaleChroma(rgb, lab, 1.0 + saturation);
}


vec3 applyVibrance(vec3 rgb, float vibrance)
{
    if (abs(vibrance) < 1e-5 || calc_Y(rgb) < 1e-6) {
        return rgb;
    }

    vec3 lab = linearSRGBToOKLab(rgb);

    float C = length(lab.yz);
    if (C < 1e-5) {
        return rgb;
    }

    float chromaRatio = C / max(lab.x, 1e-4);

    // Positive: acts mostly on muted colors. Negative: acts mostly on saturated colors.
    float mutedMask = 1.0 - smoothstep(0.05, 0.35, chromaRatio);
    mutedMask *= mutedMask;
    float mask = (vibrance > 0.0) ? mutedMask : (1.0 - mutedMask * 0.5);

    // Skin tone protection (OKLab hue ~ 30..80 degrees) when boosting
    if (vibrance > 0.0) {
        float hue  = atan(lab.z, lab.y);
        float skin = exp(-0.5 * pow((hue - radians(55.0)) / radians(20.0), 2.0));
        mask *= 1.0 - 0.6 * skin;
    }

    return scaleChroma(rgb, lab, 1.0 + vibrance * mask);
}


// Log-space S-curve
// it rolls back to 1 at the extremes so HDR highlights are not pushed to infinity.
float contrastCurve(float e, float contrast)
{
    const float RANGE = 3.0; // stops
    return e + contrast * RANGE * tanh(e / RANGE);
}


void main()
{
    const vec3 source = max(texture(i_image, i_uv).rgb, vec3(0.0));

    const float Ysrc  = calc_Y(source);
    const float eSrc  = calc_e(Ysrc);
    const float eBase = computeLogBase(eSrc);

    // Local detail (source only, independent of any tonal adjustment)
    const float eDetail = eSrc - eBase;

    // --- Tone ---------------------------------------------------------------
    // Global tone ops are applied to the base layer; detail is added back so
    // local contrast / texture is preserved (as in professional raw editors).
    float base = eBase;

    base = contrastCurve(base, _standardAdjustments.params.contrast);

    const float highlightMask = smoothstep(0.0, 4.0, base);
    const float shadowMask    = 1.0 - smoothstep(-5.0, 0.0, base);

    base += _standardAdjustments.params.highlights * 2.0 * highlightMask;
    base += _standardAdjustments.params.shadows    * 2.0 * shadowMask;

    // Clarity: midtone-weighted local contrast boost, soft-limited to avoid halos
    const float midMask = exp(-0.5 * (base / 2.0) * (base / 2.0));
    const float detail  = eDetail * (1.0 + _standardAdjustments.params.clarity * midMask);

    float e = base + 1.5 * tanh(detail / 1.5);
    float Y = Yg * exp2(e);

    // Whites / Blacks: levels on luminance (hue preserving)
    const float black = _standardAdjustments.params.black;
    const float white = _standardAdjustments.params.white;
    Y = (Y - black) / max(white - black, 1e-4);

    // Soft toe instead of hard clipping to zero
    const float TOE = 0.002;
    Y = (Y > TOE) ? Y : TOE * exp(Y / TOE - 1.0);

    vec3 color = scaleToLuminance(source, Ysrc, Y);

    // --- Color --------------------------------------------------------------
    color = applyVibrance  (color, _standardAdjustments.params.vibrance);
    color = applySaturation(color, _standardAdjustments.params.saturation);

    // --- Gamma (on luminance, hue preserving) -------------------------------
    const float Yc = calc_Y(color);
    color = scaleToLuminance(color, Yc, pow(max(Yc, 0.0), 1.0 / _standardAdjustments.params.gamma));

    o_color = vec4(color, 1.0);
}

