#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/color_grading.h"
#include "common/color_transform.glsl"


// Adjustments of the image after its tones: color mixer (HSL panel of
// Lightroom) and vignette. As the standard adjustments, they work on the
// linear, scene-referred image.


// --- Color mixer -------------------------------------------------------------

// OKLab hues of the color ranges (radians), increasing. A hue between two of
// them is shared by both ranges.
const float MIXER_HUES[COLOR_MIXER_COLORS] = float[](
    radians( 29.0),     // Red
    radians( 58.0),     // Orange
    radians(105.0),     // Yellow
    radians(143.0),     // Green
    radians(200.0),     // Aqua
    radians(262.0),     // Blue
    radians(300.0),     // Purple
    radians(345.0)      // Magenta
);

const float TWO_PI = 6.283185307179586;

// Largest shift of a hue, as a fraction of the distance to the next range
const float MIXER_HUE_RANGE         = 0.8;
const float MIXER_LUMINANCE_RANGE   = 1.5;      // stops

// Colorfulness (chroma / lightness) from which a color is fully adjusted: a
// grey has no hue, the hue of an almost grey one is mostly noise.
const float MIXER_MIN_CHROMA        = 0.02;
const float MIXER_FULL_CHROMA       = 0.12;


vec3 applyColorMixer(vec3 rgb)
{
    const float Y = calc_Y(rgb);

    if (_colorGrading.params.colorMixerEnabled == 0 || Y < 1e-6) {
        return rgb;
    }

    const vec3 lab = linearSRGBToOKLab(rgb);
    const float chroma = length(lab.yz);
    const float mask = smoothstep(MIXER_MIN_CHROMA, MIXER_FULL_CHROMA, chroma / max(lab.x, 1e-4));

    if (mask <= 0.0) {
        return rgb;
    }

    // Color ranges on both sides of the hue
    float hue = mod(atan(lab.z, lab.y) - MIXER_HUES[0], TWO_PI) + MIXER_HUES[0];
    int range = COLOR_MIXER_COLORS - 1;

    while (range > 0 && hue < MIXER_HUES[range]) {
        --range;
    }

    const int nextRange = (range + 1) % COLOR_MIXER_COLORS;
    const float gap = mod(MIXER_HUES[nextRange] - MIXER_HUES[range], TWO_PI);
    const float t = smoothstep(0.0, 1.0, (hue - MIXER_HUES[range]) / gap);

    const vec3 params = _colorGrading.params.colorMixer[range].xyz;
    const vec3 nextParams = _colorGrading.params.colorMixer[nextRange].xyz;

    // A hue moves toward the next range, or toward the previous one
    const float previousGap = mod(MIXER_HUES[range] - MIXER_HUES[(range + COLOR_MIXER_COLORS - 1) % COLOR_MIXER_COLORS], TWO_PI);
    const float followingGap = mod(MIXER_HUES[(nextRange + 1) % COLOR_MIXER_COLORS] - MIXER_HUES[nextRange], TWO_PI);

    const float shift     = params.x     * ((params.x     > 0.0) ? gap : previousGap);
    const float nextShift = nextParams.x * ((nextParams.x > 0.0) ? followingGap : gap);

    hue += mask * MIXER_HUE_RANGE * mix(shift, nextShift, t);

    const float saturation = 1.0 + mask * mix(params.y, nextParams.y, t);
    const float luminance  = mask * MIXER_LUMINANCE_RANGE * mix(params.z, nextParams.z, t);

    // The hue and the saturation keep the luminance
    const vec3 result = gamutCompress(okLabToLinearSRGB(
        vec3(lab.x, chroma * saturation * vec2(cos(hue), sin(hue)))
    ));

    return scaleToLuminance(result, calc_Y(result), Y * exp2(luminance));
}


// --- Vignette ----------------------------------------------------------------

// Largest change of the corners, in stops
const float VIGNETTE_DARK_RANGE  = 4.0;
const float VIGNETTE_LIGHT_RANGE = 2.0;


// Exposure of the vignette (stops) at a position of the image, in pixels from
// its center. As the post-crop vignette of Lightroom, it follows the crop.
float vignetteExposure(vec2 p)
{
    const float amount = _colorGrading.params.vignetteAmount;

    if (amount == 0.0) {
        return 0.0;
    }

    const float c = _colorGrading.params.frameCos;
    const float s = _colorGrading.params.frameSin;

    const vec2 halfSize = vec2(_colorGrading.params.frameHalfWidth, _colorGrading.params.frameHalfHeight);
    const vec2 center   = vec2(_colorGrading.params.frameCenterX,   _colorGrading.params.frameCenterY);

    // Distance to the center of the frame, 1 in the corners: ellipse of the
    // shape of the frame by default, circle or rounded rectangle otherwise.
    const float roundness = _colorGrading.params.vignetteRoundness;
    const float exponent = mix(2.0, 8.0, max(-roundness, 0.0));
    const vec2 radii = mix(halfSize, vec2(max(halfSize.x, halfSize.y)), max(roundness, 0.0));

    const vec2 q = abs(vec2(c * p.x - s * p.y, s * p.x + c * p.y) - center) / radii;
    const vec2 corner = halfSize / radii;

    const float distance = pow(
        (pow(q.x, exponent) + pow(q.y, exponent)) / (pow(corner.x, exponent) + pow(corner.y, exponent)),
        1.0 / exponent
    );

    const float middle = mix(0.35, 1.05, _colorGrading.params.vignetteMidpoint);
    const float width  = mix(0.02, 0.7, _colorGrading.params.vignetteFeather);

    return amount * ((amount < 0.0) ? VIGNETTE_DARK_RANGE : VIGNETTE_LIGHT_RANGE)
        * smoothstep(middle - width, middle + width, distance);
}


void main()
{
    const vec2 size = vec2(textureSize(i_image, 0));

    vec3 color = applyColorMixer(texelFetch(i_image, ivec2(gl_FragCoord.xy), 0).rgb);
    color *= exp2(vignetteExposure((i_uv - 0.5) * size));

    o_color = vec4(color, 1.0);
}
