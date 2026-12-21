#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/standard_adjustments.h"
#include "common/color_transform.glsl"


// Adjustments of the Basic panel of Lightroom / Camera Raw, applied in the same
// order: exposure, white balance, tone (contrast, highlights, shadows, whites,
// blacks), presence (texture, clarity, vibrance, saturation).
//
// All tonal operations work on luminance in log2 exposure space (stops relative
// to middle grey Yg) and are applied to RGB as a ratio, so hue and saturation
// are preserved and the image stays scene-referred (HDR).
//
// The log luminance of the source is split in three layers:
//
//     e = base + mid + fine
//
//  - base: large scale, edge-aware layer, the lighting of the scene. Contrast,
//          Highlights and Shadows act on this layer only: like the local tone
//          mapping of Lightroom, they change the lighting without flattening
//          the details.
//  - mid:  medium scale details (local contrast), changed by Clarity.
//  - fine: small scale details (surface texture), changed by Texture.
//
// Whites and Blacks are global: they move the ends of the tonal range once the
// layers are recombined. Whites works in stops, Blacks on display encoded
// values, where the deep shadows are not squeezed against 0: it moves the
// black point, lifting the blacks to a neutral grey or crushing them to 0.


// Tone ranges, in stops
const float CONTRAST_RANGE      = 3.0;      // half width of the contrast S-curve
const float HIGHLIGHTS_RANGE    = 2.0;      // largest shift of the highlights
const float SHADOWS_RANGE       = 2.0;      // largest shift of the shadows
const float WHITES_RANGE        = 1.0;      // largest shift of the whites

// Display white (Y = 1) and the start of the deep shadows, in stops
const float E_WHITE = -log2(Yg);
const float E_BLACK = -8.0;

// Blacks, on display encoded values (Y^(1 / BLACKS_GAMMA))
const float BLACKS_GAMMA        = 2.2;
const float BLACKS_RANGE        = 0.1;      // largest shift of the black point
const float BLACKS_EXTENT       = 0.35;     // tones affected, up to Y ~ 0.1

// Largest change of the details by Texture and Clarity, in stops (soft limit)
const float DETAIL_LIMIT = 1.5;

// White balance ranges, around the D65 white of sRGB
const float D65_CCT             = 6504.0;   // Kelvin
const float TEMPERATURE_RANGE   = 60.0;     // mired: 4680 K to 10670 K
const float TINT_RANGE          = 0.02;     // Duv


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


// --- White balance -----------------------------------------------------------

// Chromaticity (CIE 1960 uv) of the illuminant the image is assumed to be lit
// by: on the daylight locus for the temperature, moved toward green (tint > 0)
// or magenta (tint < 0) perpendicularly to the locus.
vec2 illuminantUV(float temperature, float tint)
{
    const float cct = 1e6 / (1e6 / D65_CCT - temperature * TEMPERATURE_RANGE);

    const vec2 uv      = xyToUV1960(daylightChromaticity(cct));
    const vec2 tangent = xyToUV1960(daylightChromaticity(cct * 1.01))
                       - xyToUV1960(daylightChromaticity(cct * 0.99));

    vec2 normal = normalize(vec2(-tangent.y, tangent.x));
    normal *= sign(normal.y);   // green is above the locus

    return uv + tint * TINT_RANGE * normal;
}


// As for the non raw images in Lightroom, Temperature and Tint are relative:
// the image is adapted from the illuminant they describe to the white of sRGB,
// so warming up assumes a bluer illuminant and compensates it. The luminance
// is kept, white balance only changes the colors.
vec3 applyWhiteBalance(vec3 rgb, float temperature, float tint)
{
    if ((abs(temperature) < 1e-5 && abs(tint) < 1e-5) || calc_Y(rgb) < 1e-6) {
        return rgb;
    }

    const vec3 srcWhite = xyToWhiteXYZ(uv1960ToXY(illuminantUV(temperature, tint)));
    const vec3 dstWhite = xyToWhiteXYZ(uv1960ToXY(illuminantUV(0.0, 0.0)));

    const vec3 xyz    = chromaticAdaptation(linearSRGBToXYZ(rgb), srcWhite, dstWhite);
    const vec3 result = gamutCompress(xyzToLinearSRGB(xyz));

    return scaleToLuminance(result, calc_Y(result), calc_Y(rgb));
}


// --- Luminance layers --------------------------------------------------------

float sampleLogLuminance(vec2 uv)
{
    const vec3 c = max(texture(i_image, uv).rgb, vec3(0.0));
    return calc_e(calc_Y(c)) + _standardAdjustments.params.exposure;
}


// Edge-aware (bilateral) blur of the log luminance: base layer.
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

            float e  = sampleLogLuminance(i_uv + offset * texelSize);
            float de = e - eCenter;

            // Spatial and range gaussians, in a single exp()
            float w = exp(-d2 / (2.0 * SIGMA_S * SIGMA_S)
                          - (de * de) / (2.0 * SIGMA_R * SIGMA_R));

            sum    += e * w;
            weight += w;
        }
    }

    return sum / max(weight, 1e-6);
}


// Small gaussian blur of the log luminance: separates the fine texture from
// the medium scale details.
float computeLogSmall()
{
    const int   RADIUS  = 1;
    const float STEP    = 1.5;          // pixels between taps (bilinear filtered)
    const float SIGMA_S = 1.5;          // pixels

    vec2 texelSize = 1.0 / vec2(textureSize(i_image, 0));

    float sum    = 0.0;
    float weight = 0.0;

    for (int s = -RADIUS; s <= RADIUS; ++s) {
        for (int t = -RADIUS; t <= RADIUS; ++t) {
            vec2  offset = vec2(float(s), float(t)) * STEP;
            float w      = exp(-dot(offset, offset) / (2.0 * SIGMA_S * SIGMA_S));

            sum    += sampleLogLuminance(i_uv + offset * texelSize) * w;
            weight += w;
        }
    }

    return sum / weight;
}


// --- Tone --------------------------------------------------------------------

// Log-space S-curve around middle grey
// it rolls back to 1 at the extremes so HDR highlights are not pushed to infinity.
float contrastCurve(float e, float contrast)
{
    return e + contrast * CONTRAST_RANGE * tanh(e / CONTRAST_RANGE);
}


// Luminance after the Blacks adjustment: shift of the display encoded value,
// largest at black and fading out at BLACKS_EXTENT. Monotonic over the slider
// range; crushed tones are clipped to 0.
float applyBlacks(float Y, float blacks)
{
    if (abs(blacks) < 1e-5) {
        return Y;
    }

    const float p = pow(max(Y, 0.0), 1.0 / BLACKS_GAMMA);
    const float w = max(1.0 - p / BLACKS_EXTENT, 0.0);

    return pow(max(p + blacks * BLACKS_RANGE * w * w, 0.0), BLACKS_GAMMA);
}


// --- Color -------------------------------------------------------------------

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


void main()
{
    const float exposure = _standardAdjustments.params.exposure;

    const vec3 source = exp2(exposure) * max(texture(i_image, i_uv).rgb, vec3(0.0));

    // --- White balance -------------------------------------------------------
    vec3 color = applyWhiteBalance(
        source,
        _standardAdjustments.params.temperature,
        _standardAdjustments.params.tint
    );

    // --- Luminance layers ----------------------------------------------------
    // From the exposed source only, independently of any other adjustment
    // (white balance keeps the luminance).
    const float Ysrc   = calc_Y(source);
    const float eSrc   = sampleLogLuminance(i_uv);

    float e = eSrc;

    // The layers are only needed by the local adjustments. Their blurs are by
    // far the most expensive part of this pass: skip them when unused, the
    // layers would add up to the source unchanged.
    const bool localAdjustments =
        _standardAdjustments.params.contrast   != 0.0 ||
        _standardAdjustments.params.highlights != 0.0 ||
        _standardAdjustments.params.shadows    != 0.0 ||
        _standardAdjustments.params.texture    != 0.0 ||
        _standardAdjustments.params.clarity    != 0.0;

    if (localAdjustments) {
        const float eSmall = computeLogSmall();
        const float eBase  = computeLogBase(eSrc);

        const float fine = eSrc   - eSmall;
        const float mid  = eSmall - eBase;

        // --- Tone (base layer) -----------------------------------------------
        float base = contrastCurve(eBase, _standardAdjustments.params.contrast);

        const float highlightMask = smoothstep(0.0, 4.0, base);
        const float shadowMask    = 1.0 - smoothstep(-5.0, 0.0, base);

        base += _standardAdjustments.params.highlights * HIGHLIGHTS_RANGE * highlightMask;
        base += _standardAdjustments.params.shadows    * SHADOWS_RANGE    * shadowMask;

        // --- Texture / Clarity (detail layers) -------------------------------
        // Clarity: medium scale local contrast, mostly in the midtones.
        const float midMask     = exp(-0.5 * (base / 2.0) * (base / 2.0));
        const float clarityGain = _standardAdjustments.params.clarity * midMask * mid;

        // Texture: small, low contrast details only. Strong edges would ring,
        // and in the deep shadows the log luminance details are mostly noise.
        const float textureMask = (1.0 - smoothstep(0.25, 1.0, abs(fine)))
                                * smoothstep(E_BLACK, E_BLACK + 3.0, eSmall);
        const float textureGain = _standardAdjustments.params.texture * textureMask * fine;

        const float detail = mid + fine + DETAIL_LIMIT * tanh((clarityGain + textureGain) / DETAIL_LIMIT);

        e = base + detail;
    }

    // --- Whites / Blacks (global) --------------------------------------------
    // Whites: the two stops below display white and everything above it.
    e += _standardAdjustments.params.whites * WHITES_RANGE * smoothstep(E_WHITE - 2.0, E_WHITE, e);

    const float Y = Yg * exp2(e);
    color = scaleToLuminance(color, Ysrc, Y);

    // Blacks: a lift is added as neutral grey, since black has no color to
    // scale, a crush scales the color down.
    const float Yb = applyBlacks(Y, _standardAdjustments.params.blacks);
    color = (Yb >= Y) ? color + vec3(Yb - Y) : scaleToLuminance(color, Y, Yb);

    // --- Color ---------------------------------------------------------------
    color = applyVibrance  (color, _standardAdjustments.params.vibrance);
    color = applySaturation(color, _standardAdjustments.params.saturation);

    // --- Gamma (on luminance, hue preserving) --------------------------------
    const float Yc = calc_Y(color);
    color = scaleToLuminance(color, Yc, pow(max(Yc, 0.0), 1.0 / _standardAdjustments.params.gamma));

    o_color = vec4(color, 1.0);
}
