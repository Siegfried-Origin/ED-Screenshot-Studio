#version 450 core

layout(location = 0) out vec4 o_color;
layout(location = 1) out vec2 o_depth;

#include "bindings/dof/dof_background.h"
#include "dof/dof_common.glsl"


// Reconstruction of the background hidden by the blurred objects, at the
// processing resolution.
//
// The edges of a blurred object are partly transparent: the background
// behind them must show through, but the image does not have it. As the
// layered depth of field methods (e.g. Kosloff et al., "Depth of Field
// Postprocessing for Layered Scenes", 2009; Schedl and Wimmer, "A Layered
// Depth-of-Field Method for Solving Partial Occlusion", 2012), the gather
// uses a second layer of the image, behind the first one, filled from the
// visible background around.
//
// The fill mirrors the background across the outline of the object (as the
// background reconstruction of "Next Generation Post Processing in Call of
// Duty: Advanced Warfare", Jimenez, 2014): the hidden pixel at a distance
// inside the outline takes the visible pixel at the same distance outside.
// Unlike a diffusion of the outline colors, it keeps the texture and the
// small details (stars, lights) of the background. The pixel looks for the
// outline in several directions, the closest ones weigh the most, and only
// the background of the closest one counts (a station and the planet behind
// it are not mixed).
//
// Only the inside of the objects within their own CoC of their outline is
// filled: farther inside, their blur covers the background entirely. The
// guess is less and less reliable away from the outline: its weight
// decreases to 0 at the CoC, where the gather falls back on the normalization
// of the visible image.
//
// Output:
// - o_color: rgb = color of the background, a = its signed CoC;
// - o_depth: x = log2 of its depth, y = weight of the guess in [0, 1], 0
//   where there is no background (the outputs are then undefined).


// Directions in which the outline is looked for.
const int DIRECTIONS = 24;


void main()
{
    const ivec2 size = textureSize(i_image, 0);
    const ivec2 pixel = ivec2(gl_FragCoord.xy);

    const float ownCoc = texelFetch(i_image, pixel, 0).a;
    const float ownLogDepth = texelFetch(i_depth, pixel, 0).r;

    // Part of the object which its blur turns transparent.
    const float radius = min(abs(ownCoc), _dof.params.maxRadius / _dof.params.downscale);

    o_color = vec4(0.f);
    o_depth = vec2(0.f);

    if (radius < 1.f) {
        return;
    }

    // Background found in each direction: texel to mirror, and distance to
    // the outline.
    ivec2 mirrors[DIRECTIONS];
    float distances[DIRECTIONS];

    int closest = -1;

    for (int i = 0; i < DIRECTIONS; i++) {
        const float angle = 2.f * PI * float(i) / float(DIRECTIONS);
        const vec2 direction = vec2(cos(angle), sin(angle));

        distances[i] = 0.f;

        for (float t = 1.f; t <= radius; t += 1.f) {
            const ivec2 outside = pixel + ivec2(round(direction * t));

            if (any(lessThan(outside, ivec2(0))) || any(greaterThanEqual(outside, size))) {
                break;
            }

            const float logDepth = texelFetch(i_depth, outside, 0).r;

            if (logDepth < ownLogDepth && depth_edge(logDepth, ownLogDepth) > 0.5f) {
                // Mirror of this pixel across the outline, or the first
                // background pixel when the mirror is not background.
                const ivec2 mirror = clamp(pixel + ivec2(round(direction * 2.f * t)), ivec2(0), size - 1);
                const float mirrorLogDepth = texelFetch(i_depth, mirror, 0).r;
                const bool behind = mirrorLogDepth < ownLogDepth && depth_edge(mirrorLogDepth, ownLogDepth) > 0.5f;

                mirrors[i] = behind ? mirror : outside;
                distances[i] = t;

                if (closest < 0 || t < distances[closest]) {
                    closest = i;
                }

                break;
            }
        }
    }

    if (closest < 0) {
        return;
    }

    // Background of the closest outline, averaged over the directions which
    // see the same one, weighted by the inverse squared distance.
    const float referenceLogDepth = texelFetch(i_depth, mirrors[closest], 0).r;

    vec4 colorSum = vec4(0.f);
    float logDepthSum = 0.f;
    float weightSum = 0.f;

    for (int i = 0; i < DIRECTIONS; i++) {
        if (distances[i] == 0.f) {
            continue;
        }

        const float logDepth = texelFetch(i_depth, mirrors[i], 0).r;

        if (depth_edge(logDepth, referenceLogDepth) > 0.5f) {
            continue;
        }

        const float weight = 1.f / (distances[i] * distances[i]);

        colorSum    += texelFetch(i_image, mirrors[i], 0) * weight;
        logDepthSum += logDepth * weight;
        weightSum   += weight;
    }

    o_color = colorSum / weightSum;
    o_depth = vec2(logDepthSum / weightSum, 1.f - distances[closest] / radius);
}
