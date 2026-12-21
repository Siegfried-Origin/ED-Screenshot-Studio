// Last adjustments of the image: tone curves and film grain. They work on sRGB
// encoded values, as displayed: they come after the tone mapping. The HDR
// target gets them too, without tone mapping.
//
// To be included after a binding declaring _finishing (FinishingParams).

#include "common/srgb.glsl"


// -----------------------------------------------------------------------------
// Tone curves
// -----------------------------------------------------------------------------

// Curves of the r, g and b channels, or curve of all the channels (a), at the
// given encoded values.
vec3 sampleCurves(vec3 encoded, ivec3 curves)
{
    const vec3 position = clamp(encoded, 0.0, 1.0) * float(TONE_CURVE_SIZE - 1);
    const ivec3 index = min(ivec3(position), TONE_CURVE_SIZE - 2);
    const vec3 t = position - vec3(index);

    vec3 result;

    for (int i = 0; i < 3; ++i) {
        result[i] = mix(
            _finishing.params.toneCurves[index[i]][curves[i]],
            _finishing.params.toneCurves[index[i] + 1][curves[i]],
            t[i]
        );
    }

    return result;
}


// Curves applied to linear values. Over the display white, the curves go on
// with the same gain as at white, so that the highlights stay HDR.
vec3 applyCurves(vec3 linear, ivec3 curves)
{
    const vec3 gain = max(linear, 1.0);

    return gain * decodeSRGB(sampleCurves(encodeSRGB(linear), curves));
}


vec3 applyToneCurves(vec3 linear)
{
    if (_finishing.params.toneCurvesEnabled == 0) {
        return linear;
    }

    // Curve of all the channels: as Lightroom, it moves the smallest and the
    // largest channels and keeps the third one at the same relative place
    // between them. A steep curve does not shift the hues.
    const float low  = min(linear.r, min(linear.g, linear.b));
    const float high = max(linear.r, max(linear.g, linear.b));

    const vec2 range = applyCurves(vec3(low, high, 0.0), ivec3(3)).xy;
    const float scale = (high > low) ? (range.y - range.x) / (high - low) : 0.0;

    const vec3 color = max(range.x + (linear - low) * scale, 0.0);

    return applyCurves(color, ivec3(0, 1, 2));
}


// -----------------------------------------------------------------------------
// Film grain
// -----------------------------------------------------------------------------

// Largest deviation of the grain (standard deviation, encoded values)
const float GRAIN_RANGE = 0.07;

// Size of the coarse grain relative to the fine one
const float GRAIN_COARSE_SCALE = 2.6;


// Integer hash (PCG 2D, https://jcgt.org/published/0009/03/02/)
uvec2 pcg2d(uvec2 v)
{
    v = v * 1664525u + 1013904223u;

    v.x += v.y * 1664525u;
    v.y += v.x * 1664525u;
    v ^= v >> 16u;

    v.x += v.y * 1664525u;
    v.y += v.x * 1664525u;
    v ^= v >> 16u;

    return v;
}


// Random value of a cell, of variance 1 (sum of 2 uniform values).
float grainCell(ivec2 cell)
{
    const vec2 random = vec2(pcg2d(uvec2(cell))) / 4294967295.0;

    return (random.x + random.y - 1.0) * sqrt(6.0);
}


// Smooth noise of variance 1 everywhere, with cells of size 1.
float grainNoise(vec2 position)
{
    const ivec2 cell = ivec2(floor(position));
    const vec2 t = smoothstep(0.0, 1.0, fract(position));

    const vec4 weights = vec4(
        (1.0 - t.x) * (1.0 - t.y),
        t.x         * (1.0 - t.y),
        (1.0 - t.x) * t.y,
        t.x         * t.y
    );

    const vec4 values = vec4(
        grainCell(cell),
        grainCell(cell + ivec2(1, 0)),
        grainCell(cell + ivec2(0, 1)),
        grainCell(cell + ivec2(1, 1))
    );

    // Without this normalization, the grid of the cells would show up.
    return dot(weights, values) / length(weights);
}


// Monochrome grain, strongest in the midtones: the black and the white of a
// film have none. pixel is the position in the image, in pixels.
vec3 applyGrain(vec3 encoded, vec2 pixel)
{
    if (_finishing.params.grainAmount <= 0.0) {
        return encoded;
    }

    // Turned grids, so that the cells do not line up with the pixels.
    const mat2 fineRotation   = mat2(0.8, 0.6, -0.6, 0.8);
    const mat2 coarseRotation = mat2(0.6, -0.8, 0.8, 0.6);

    const vec2 position = pixel / _finishing.params.grainSize;

    const float fine   = grainNoise(fineRotation * position);
    const float coarse = grainNoise(coarseRotation * position / GRAIN_COARSE_SCALE + 1000.0);

    const vec2 weights = vec2(1.0, _finishing.params.grainRoughness);
    const float grain = dot(weights, vec2(fine, coarse)) / length(weights);

    const float luma = clamp(dot(encoded, vec3(0.2126, 0.7152, 0.0722)), 0.0, 1.0);
    const float response = 2.0 * sqrt(luma) * (1.0 - luma);

    return max(encoded + _finishing.params.grainAmount * GRAIN_RANGE * response * grain, 0.0);
}
