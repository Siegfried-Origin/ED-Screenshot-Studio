#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include <bindings/bloom/bloom.h>


float karis_weight(in vec3 col)
{
    // Rec. 709 luminance coefficients in luma (non linear sRGB)
    float luma = dot(pow(col, vec3(1.f/2.2f)), vec3(0.2126f, 0.7152f, 0.0722f));
    return 1.f / (1.f + luma);
}


void main()
{
    const vec2 srcTexelSize = 1.f / vec2(textureSize(i_image, 0));
    const float dx = srcTexelSize.x;
    const float dy = srcTexelSize.y;
    
    // Pattern:
    // # - # - #
    // - # - # -
    // # - # - #
    // - # - # -
    // # - # - #

    // Central pixel
    // 0 - 0 - 0
    // - 0 - 0 -
    // 0 - A - 0
    // - 0 - 0 -
    // 0 - 0 - 0
    const vec3 a = texture(i_image, i_uv).rgb;

    // Surrounding pixels
    // 0 - 0 - 0
    // - B - C -
    // 0 - # - 0
    // - D - E -
    // 0 - 0 - 0
    const vec3 b = texture(i_image, i_uv + vec2(-dx,  dy)).rgb;
    const vec3 c = texture(i_image, i_uv + vec2( dx,  dy)).rgb;
    const vec3 d = texture(i_image, i_uv + vec2(-dx, -dy)).rgb;
    const vec3 e = texture(i_image, i_uv + vec2( dx, -dy)).rgb;

    // Cross pixels
    // 0 - F - 0
    // - # - # -
    // G - # - H
    // - # - # -
    // 0 - I - 0
    const vec3 f = texture(i_image, i_uv + vec2(    0,  2*dy)).rgb;
    const vec3 g = texture(i_image, i_uv + vec2(-2*dx,     0)).rgb;
    const vec3 h = texture(i_image, i_uv + vec2( 2*dx,     0)).rgb;
    const vec3 i = texture(i_image, i_uv + vec2(    0, -2*dy)).rgb;

    // Peripheric pixels
    // K - # - L
    // - # - # -
    // # - # - #
    // - # - # -
    // M - # - N
    const vec3 k = texture(i_image, i_uv + vec2(-2*dx,  2*dy)).rgb;
    const vec3 l = texture(i_image, i_uv + vec2( 2*dx,  2*dy)).rgb;
    const vec3 m = texture(i_image, i_uv + vec2(-2*dx, -2*dy)).rgb;
    const vec3 n = texture(i_image, i_uv + vec2( 2*dx, -2*dy)).rgb;

    vec3 downsample;

    if (enable_karis_average) {
        // K - F - L
        // - B - C -
        // G - A - H
        // - D - E -
        // M - I - N

        // Average of each 2x2 block (equal scale for all blocks so the
        // luminance-based weighting stays consistent).
        const vec3 avg1 = (k + f + a + g) * 0.25f;
        const vec3 avg2 = (f + l + a + h) * 0.25f;
        const vec3 avg3 = (a + h + n + i) * 0.25f;
        const vec3 avg4 = (g + a + i + m) * 0.25f;
        const vec3 avg5 = (b + c + d + e) * 0.25f;

        // Combine the bloom box weights with the Karis (firefly) weights.
        const float w1 = 0.125f * karis_weight(avg1);
        const float w2 = 0.125f * karis_weight(avg2);
        const float w3 = 0.125f * karis_weight(avg3);
        const float w4 = 0.125f * karis_weight(avg4);
        const float w5 = 0.5f   * karis_weight(avg5);

        // Normalized weighted average -> energy conserving on flat input.
        downsample =
            (avg1 * w1 + avg2 * w2 + avg3 * w3 + avg4 * w4 + avg5 * w5) /
            (w1 + w2 + w3 + w4 + w5);
    }
    else {
        downsample = max(
            a               * 0.125f  + // (0.125 * 4) / 4
            (b + c + d + e) * 0.125f  + // (0.5   * 1) / 4
            (f + g + h + i) * 0.0625f + // (0.125 * 2) / 4
            (k + l + m + n) * 0.03125f, // (0.125 * 1) / 4
            0.0001f
        );
    }

    o_color = vec4(downsample, 1.f);
}