#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec2 o_layers;

#include "bindings/luminance_layers.h"
#include "common/color_transform.glsl"


// Blurs of the log2 luminance of an image, in stops relative to middle grey,
// separating the layers of the local adjustments (see
// standard_adjustments.frag):
//
//  - x: small blur, without the fine texture (base + mid).
//  - y: large edge-aware blur, the lighting of the scene (base).
//
// They only depend on the image, not on the adjustments: this expensive pass
// only runs when the image changes.


float sampleLogLuminance(vec2 uv)
{
    const vec3 c = max(texture(i_image, uv).rgb, vec3(0.0));
    return calc_e(calc_Y(c));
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


void main()
{
    o_layers = vec2(
        computeLogSmall(),
        computeLogBase(sampleLogLuminance(i_uv))
    );
}
