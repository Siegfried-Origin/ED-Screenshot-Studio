#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/cutout/cutout_edges.h"


// Moves and softens the edges of the cutout. The coverage is blurred by a
// Gaussian: across an edge, it then follows the normal distribution, which gives
// the distance to the edge.

const int   SAMPLES         = 96;
const float GOLDEN_ANGLE    = 2.399963229728653;
const float INV_SQRT_2PI    = 0.3989422804014327;


// Cumulative normal distribution (Abramowitz and Stegun 26.2.17).
float normalCDF(float x)
{
    const float t = 1.0 / (1.0 + 0.2316419 * abs(x));
    const float tail = INV_SQRT_2PI * exp(-0.5 * x * x) * t * (0.319381530 + t * (-0.356563782
        + t * (1.781477937 + t * (-1.821255978 + t * 1.330274429))));

    return (x >= 0.0) ? 1.0 - tail : tail;
}


// Uniform samples of a disc on a spiral, weighted by the Gaussian.
float blurredCoverage(float sigma)
{
    const vec2 texel = 1.0 / vec2(textureSize(i_coverage, 0));
    const float radius = 2.5 * sigma;

    float sum = 0.0;
    float weights = 0.0;

    for (int i = 0; i < SAMPLES; ++i) {
        const float r = radius * sqrt((float(i) + 0.5) / float(SAMPLES));
        const float angle = float(i) * GOLDEN_ANGLE;
        const float weight = exp(-0.5 * (r * r) / (sigma * sigma));

        sum += weight * textureLod(i_coverage, i_uv + r * vec2(cos(angle), sin(angle)) * texel, 0.0).r;
        weights += weight;
    }

    return sum / weights;
}


void main()
{
    const float shift   = _cutout.params.edgeShift;
    const float feather = _cutout.params.edgeFeather;

    float coverage = texelFetch(i_coverage, ivec2(gl_FragCoord.xy), 0).r;

    if (shift != 0.0 || feather > 0.0) {
        const float sigma = max(max(0.5 * feather, abs(shift)), 0.5);

        // Value of the blurred coverage on the new edge, and its slope there.
        const float x = -shift / sigma;
        const float level = normalCDF(x);
        const float slope = INV_SQRT_2PI * exp(-0.5 * x * x) / sigma;

        // The transition is never sharper than a pixel.
        const float width = max(feather, 1.0);

        coverage = clamp(0.5 + (blurredCoverage(sigma) - level) / (slope * width), 0.0, 1.0);
        coverage = (feather > 1.0) ? smoothstep(0.0, 1.0, coverage) : coverage;
    }

    // No outline yet
    o_color = vec4(coverage, 0.0, 0.0, 0.0);
}
