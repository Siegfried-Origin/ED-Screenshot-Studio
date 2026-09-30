#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include <bindings/bloom/bloom.h>


void main()
{
    const vec2 srcTexelSize = 1.f / vec2(textureSize(i_image, 0));

    // Tent-filter radius in source texels
    // filter_radius == 1 keeps the 3x3 tent,
    // larger values widen the bloom.
    const float dx = srcTexelSize.x * filter_radius;
    const float dy = srcTexelSize.y * filter_radius;

    // Filter
    // 1 2 1
    // 2 4 2
    // 1 2 1

    // Central pixel
    vec3 A = texture(i_image, i_uv).rgb;

    // Cross pixels
    vec3 B = texture(i_image, i_uv + vec2(-dx,  0)).rgb;
    vec3 C = texture(i_image, i_uv + vec2( dx,  0)).rgb;
    vec3 D = texture(i_image, i_uv + vec2( 0, -dy)).rgb;
    vec3 E = texture(i_image, i_uv + vec2( 0,  dy)).rgb;

    // Diag pixels
    vec3 F = texture(i_image, i_uv + vec2(-dx, -dy)).rgb;
    vec3 G = texture(i_image, i_uv + vec2(-dx,  dy)).rgb;
    vec3 H = texture(i_image, i_uv + vec2( dx,  dy)).rgb;
    vec3 I = texture(i_image, i_uv + vec2( dx, -dy)).rgb;

    o_color = vec4(
        (
            4.f * A + 
            2.f * (B + C + D + E) +
            1.f * (F + G + H + I)
        ) / 16.f,
        1.f
    );
}