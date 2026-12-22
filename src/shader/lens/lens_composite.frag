#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/lens/lens_composite.h"
#include "common/color_transform.glsl"


// Shift of the red and of the blue in the corners for an aberration of 1, as a
// fraction of their distance to the center
const float CHROMATIC_ABERRATION_RANGE = 0.006;

// Enough for one sample per pixel up to the corners of a 4K image with the
// strongest aberration: with less, the stars turn into dotted lines.
const int CHROMATIC_ABERRATION_MAX_SAMPLES = 136;

const float SPIKES_RANGE    = 0.5;
const float HALATION_RANGE  = 2.0;

// The light reflected by the back of the film goes through all its layers: it
// mostly exposes the deepest one, sensitive to red.
const vec3 HALATION_COLOR = vec3(1.0, 0.22, 0.04);


// Lateral chromatic aberration: the magnification of the lens depends on the
// wavelength, more and more so away from the center. The wavelengths are
// sampled from blue (-1) to red (1), to get a continuous fringe instead of 3
// separate images.
vec3 chromaticAberration(vec2 uv)
{
    const vec2 size = vec2(textureSize(i_image, 0));

    const vec2 center = uv - 0.5;
    const vec2 p = center * size;
    const float r2 = dot(p, p) / (0.25 * dot(size, size));  // 1 in the corners

    // The shift is in r^3 by default, from r^5 to r with the spread.
    const float profile = pow(max(r2, 1e-6), 1.0 - _lens.params.chromaticAberrationSpread);
    const vec2 shift = center * (_lens.params.chromaticAberration * CHROMATIC_ABERRATION_RANGE * profile);

    // About one sample per pixel, an odd number to include the green.
    const int halfCount = clamp(int(ceil(length(shift * size))), 1, CHROMATIC_ABERRATION_MAX_SAMPLES / 2);

    vec3 color = vec3(0.0);
    vec3 weights = vec3(0.0);

    for (int i = -halfCount; i <= halfCount; ++i) {
        const float wavelength = float(i) / float(halfCount);
        const vec3 weight = vec3(max(wavelength, 0.0), 1.0 - abs(wavelength), max(-wavelength, 0.0));

        color   += weight * textureLod(i_image, uv + shift * wavelength, 0.0).rgb;
        weights += weight;
    }

    return color / weights;
}


void main()
{
    vec3 color = (_lens.params.chromaticAberration > 0.0)
        ? chromaticAberration(i_uv)
        : texelFetch(i_image, ivec2(gl_FragCoord.xy), 0).rgb;

    // The images of the effects are only valid when they are enabled
    if (_lens.params.spikes > 0.0) {
        color += _lens.params.spikes * SPIKES_RANGE * textureLod(i_spikes, i_uv, 0.0).rgb;
    }

    if (_lens.params.halation > 0.0) {
        color += _lens.params.halation * HALATION_RANGE * calc_Y(textureLod(i_halation, i_uv, 0.0).rgb) * HALATION_COLOR;
    }

    o_color = vec4(color, 1.0);
}
