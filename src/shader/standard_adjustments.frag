#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/standard_adjustments.h"
#include "common/color_transform.glsl"
#include "masks/local_masks.glsl"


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
// The blurs separating the layers are computed by luminance_layers.frag.
//
// Whites and Blacks are global: they move the ends of the tonal range once the
// layers are recombined. Whites works in stops, Blacks on display encoded
// values, where the deep shadows are not squeezed against 0: it moves the
// black point, lifting the blacks to a neutral grey or crushing them to 0.
//
// The local masks (see local_masks.glsl) change the adjustments per pixel.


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


// Adjustments of the pixel: the ones of the whole image plus the ones of the
// masks covering it. Everything is then done in a single pass, whatever the
// number of masks.
StandardAdjustmentsParams applyLocalMasks(StandardAdjustmentsParams params)
{
    if (_localMasks.params.count == 0) {
        return params;
    }

    vec4 tone   = vec4(params.exposure, params.contrast, params.highlights, params.shadows);
    vec4 detail = vec4(params.whites, params.blacks, params.texture, params.clarity);
    vec4 color  = vec4(params.temperature, params.tint, params.vibrance, params.saturation);

    for (int i = 0; i < _localMasks.params.count; ++i) {
        const LocalMaskParams mask = _localMasks.params.masks[i];
        const float weight = localMaskWeight(mask, gl_FragCoord.xy);

        tone   += weight * mask.tone;
        detail += weight * mask.detail;
        color  += weight * mask.color;
    }

    // The exposure has no limit, the other adjustments stay in the range they
    // are designed for.
    tone.yzw = clamp(tone.yzw, -1.0, 1.0);
    detail   = clamp(detail,   -1.0, 1.0);
    color    = clamp(color,    -1.0, 1.0);

    params.exposure    = tone.x;
    params.contrast    = tone.y;
    params.highlights  = tone.z;
    params.shadows     = tone.w;
    params.whites      = detail.x;
    params.blacks      = detail.y;
    params.texture     = detail.z;
    params.clarity     = detail.w;
    params.temperature = color.x;
    params.tint        = color.y;
    params.vibrance    = color.z;
    params.saturation  = color.w;

    return params;
}


void main()
{
    const StandardAdjustmentsParams params = applyLocalMasks(_standardAdjustments.params);

    const float exposure = params.exposure;

    const vec3 source = exp2(exposure) * max(texture(i_image, i_uv).rgb, vec3(0.0));

    // --- White balance -------------------------------------------------------
    vec3 color = applyWhiteBalance(
        source,
        params.temperature,
        params.tint
    );

    // --- Luminance layers ----------------------------------------------------
    // From the source only, independently of any adjustment (white balance
    // keeps the luminance). The exposure shifts them all by the same amount.
    const float Ysrc   = calc_Y(source);
    const float eSrc   = calc_e(Ysrc);

    float e = eSrc;

    // The layers are only needed by the local adjustments, and only computed
    // then: they would add up to the source unchanged. Keep this condition in
    // sync with ImageProcessingRenderer::localAdjustmentsEnabled(), which also
    // looks at the adjustments of the masks.
    const bool localAdjustments =
        params.contrast   != 0.0 ||
        params.highlights != 0.0 ||
        params.shadows    != 0.0 ||
        params.texture    != 0.0 ||
        params.clarity    != 0.0;

    if (localAdjustments) {
        const vec2 layers = texture(i_layers, i_uv).xy + exposure;

        const float eSmall = layers.x;
        const float eBase  = layers.y;

        const float fine = eSrc   - eSmall;
        const float mid  = eSmall - eBase;

        // --- Tone (base layer) -----------------------------------------------
        float base = contrastCurve(eBase, params.contrast);

        const float highlightMask = smoothstep(0.0, 4.0, base);
        const float shadowMask    = 1.0 - smoothstep(-5.0, 0.0, base);

        base += params.highlights * HIGHLIGHTS_RANGE * highlightMask;
        base += params.shadows    * SHADOWS_RANGE    * shadowMask;

        // --- Texture / Clarity (detail layers) -------------------------------
        // Clarity: medium scale local contrast, mostly in the midtones.
        const float midMask     = exp(-0.5 * (base / 2.0) * (base / 2.0));
        const float clarityGain = params.clarity * midMask * mid;

        // Texture: small, low contrast details only. Strong edges would ring,
        // and in the deep shadows the log luminance details are mostly noise.
        const float textureMask = (1.0 - smoothstep(0.25, 1.0, abs(fine)))
                                * smoothstep(E_BLACK, E_BLACK + 3.0, eSmall);
        const float textureGain = params.texture * textureMask * fine;

        const float detail = mid + fine + DETAIL_LIMIT * tanh((clarityGain + textureGain) / DETAIL_LIMIT);

        e = base + detail;
    }

    // --- Whites / Blacks (global) --------------------------------------------
    // Whites: the two stops below display white and everything above it.
    e += params.whites * WHITES_RANGE * smoothstep(E_WHITE - 2.0, E_WHITE, e);

    const float Y = Yg * exp2(e);
    color = scaleToLuminance(color, Ysrc, Y);

    // Blacks: a lift is added as neutral grey, since black has no color to
    // scale, a crush scales the color down.
    const float Yb = applyBlacks(Y, params.blacks);
    color = (Yb >= Y) ? color + vec3(Yb - Y) : scaleToLuminance(color, Y, Yb);

    // --- Color ---------------------------------------------------------------
    color = applyVibrance  (color, params.vibrance);
    color = applySaturation(color, params.saturation);

    // --- Gamma (on luminance, hue preserving) --------------------------------
    const float Yc = calc_Y(color);
    color = scaleToLuminance(color, Yc, pow(max(Yc, 0.0), 1.0 / params.gamma));

    o_color = vec4(color, 1.0);
}
