#version 450 core

layout(location = 0) in vec2 i_uv;

layout(location = 0) out vec4 o_background;
layout(location = 1) out vec4 o_foreground;

#include "bindings/dof/dof_gather.h"
#include "dof/dof_common.glsl"


// Bokeh filter at the processing resolution, two modes.
//
// Hybrid (default), scatter-as-gather as in "Next Generation Post Processing
// in Call of Duty: Advanced Warfare" (Jimenez, SIGGRAPH 2014) and the
// Diaphragm DOF of Unreal Engine ("A Life of a Bokeh", Abadie, SIGGRAPH
// 2018): each sample spreads its color over the aperture shape scaled by its
// own CoC radius, weighted by the inverse of the shape area so the energy is
// preserved. The bright highlights are not gathered: they are scattered as
// sprites afterward (see dof_scatter). Two layers are gathered:
// - background: samples behind the focus plane (and in focus). They are
//   occluded by a closer, sharper pixel, so their spread is limited to the
//   CoC of this pixel (none on a foreground pixel: the background behind a
//   foreground object is unknown, the object itself stands for it).
// - foreground: samples in front of the focus plane. They are never occluded
//   and are composited over the background with their coverage as alpha. A
//   foreground pixel is opaque, its blur only spreads outward.
// Output:
// - o_background: rgb = background color, a = 1.
// - o_foreground: rgb = foreground color, a = foreground coverage.
//
// Layered, as the layered renderers of the occlusion-aware bokeh rendering
// literature (e.g. "Dr. Bokeh", Sheng et al., CVPR 2024): the scene is sliced
// into DOF_LAYER_COUNT layers of CoC. Each layer is blurred with the aperture
// shape of its own CoC, then the layers are composited from the farthest to
// the nearest: the blurred edges of a foreground object let the background
// show through. What the image does not show (behind the foreground) is
// filled by normalizing the composite with its total coverage.
// Output:
// - o_background: rgb = blurred color without the in-focus layers, a = part
//   of the in-focus layers, taken from the full resolution image.
// - o_foreground: unused.


// Foreground samples are the ones clearly in front of the focus plane
// (processing resolution pixels).
const float FOREGROUND_THRESHOLD = -0.5f;

// Layers whose CoC is under this radius (processing resolution pixels) are
// taken as in focus.
const float SHARP_LAYER_RADIUS = 1.f;

const int CENTER_LAYER = DOF_LAYER_COUNT / 2;


// Layered mode: signed CoC radius of a layer. The layers are denser near the
// focus, where the eye is the most sensitive to the blur size.
float layer_coc(int layer, float maxCoc)
{
    const float t = float(layer - CENTER_LAYER) / float(CENTER_LAYER);
    return sign(t) * t * t * maxCoc;
}


// Layered mode: continuous layer position of a CoC, the layer weights are a
// linear interpolation between the two closest layers.
float layer_position(float coc, float maxCoc)
{
    const float t = sign(coc) * sqrt(min(abs(coc) / maxCoc, 1.f));
    return clamp(float(CENTER_LAYER) * (1.f + t), 0.f, float(DOF_LAYER_COUNT - 1));
}


void main()
{
    const bool layered = _dof.params.layered > 0.5f;

    const vec2 texelSize = 1.f / vec2(textureSize(i_image, 0));
    const vec4 center = texelFetch(i_image, ivec2(gl_FragCoord.xy), 0);
    const float cocCenter = center.a;

    // Largest CoC which can reach this pixel: the max CoC of the 3x3
    // neighboring tiles (tiles are at least as large as the CoC limit).
    const ivec2 tile = ivec2(gl_FragCoord.xy) / int(_dof.params.tileSize);
    const ivec2 tilesMax = textureSize(i_tiles, 0) - 1;

    float radius = 0.f;

    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            radius = max(radius, texelFetch(i_tiles, clamp(tile + ivec2(x, y), ivec2(0), tilesMax), 0).r);
        }
    }

    // Nothing blurry around: keep the pixel as is.
    if (radius < 0.5f) {
        o_background = layered ? vec4(0.f, 0.f, 0.f, 1.f) : vec4(center.rgb, 1.f);
        o_foreground = vec4(0.f);
        return;
    }

    const int nRings = clamp(int(ceil(radius / DOF_RING_SPACING)), 1, DOF_MAX_RINGS);
    const float ringSpacing = radius / float(nRings);

    // Each sample stands for an equal part of the disc of the given radius
    // (areas are divided by PI, it cancels out).
    const int nSamples = 1 + 4 * nRings * (nRings + 1);
    const float sampleArea = radius * radius / float(nSamples);

    // A sample smaller than the sample spacing still covers its own area.
    const float minCocArea = 0.25f * ringSpacing * ringSpacing;

    // Background samples are occluded by this pixel when it is closer: their
    // spread is limited to its CoC.
    const float backgroundSpreadLimit = max(cocCenter, 0.f);

    const float maxCoc = _dof.params.maxRadius / _dof.params.downscale;

    // Hybrid mode accumulators: rgb = sum of weighted colors, a = sum of
    // weights.
    vec4 background = vec4(0.f);
    vec4 foreground = vec4(0.f);
    float foregroundCoverage = 0.f;

    // Layered mode accumulators: rgb = sum of colors in the layer, a = sum of
    // layer weights.
    vec4 layers[DOF_LAYER_COUNT];

    for (int i = 0; i < DOF_LAYER_COUNT; i++) {
        layers[i] = vec4(0.f);
    }

    // Layered mode: an in focus layer still covers this pixel's own sample.
    const float minLayerRadius = 0.5f * ringSpacing;

    for (int iRing = 0; iRing <= nRings; iRing++) {
        const float r = float(iRing) * ringSpacing;
        const int nRingSamples = max(8 * iRing, 1);

        // Rotate every other ring by half a step to break the alignment.
        const float angleOffset = 0.5f * float(iRing & 1);

        for (int iSample = 0; iSample < nRingSamples; iSample++) {
            const float angle = 2.f * PI * (float(iSample) + angleOffset) / float(nRingSamples);
            const vec2 offset = r * vec2(cos(angle), sin(angle));

            const vec4 s = textureLod(i_image, i_uv + offset * texelSize, 0.f);
            const float coc = s.a;

            // Extent of the sample's aperture shape toward this pixel (the
            // opposite direction of the offset).
            const float shape = aperture_radius(angle + PI, _dof.params);

            if (layered) {
                // The sample belongs to the two layers closest to its CoC.
                const float position = layer_position(coc, maxCoc);
                const int layer = min(int(position), DOF_LAYER_COUNT - 2);
                const float weight = position - float(layer);

                // Blur of each layer with its own aperture: the sample counts
                // when this pixel is inside the aperture of the layer.
                for (int i = layer; i <= layer + 1; i++) {
                    const float layerRadius = max(abs(layer_coc(i, maxCoc)) * shape, minLayerRadius);
                    const float coverage = clamp((layerRadius - r) / ringSpacing + 0.5f, 0.f, 1.f);

                    layers[i] += vec4(s.rgb, 1.f) * ((i == layer) ? 1.f - weight : weight) * coverage;
                }
            }
            else {
                const float cocArea = max(coc * coc * _dof.params.apertureAreaRatio, minCocArea);

                if (coc < FOREGROUND_THRESHOLD) {
                    // Coverage of this pixel by the sample's aperture,
                    // antialiased over one ring spacing so the rings do not
                    // show.
                    const float coverage = clamp((-coc * shape - r) / ringSpacing + 0.5f, 0.f, 1.f);
                    const float weight = coverage / cocArea;

                    foreground         += vec4(s.rgb, 1.f) * weight;
                    foregroundCoverage += weight * sampleArea;
                }
                else {
                    const float spread = min(max(coc, 0.f), backgroundSpreadLimit);
                    const float coverage = clamp((spread * shape - r) / ringSpacing + 0.5f, 0.f, 1.f);
                    const float weight = coverage / cocArea;

                    background += vec4(s.rgb, 1.f) * weight;
                }
            }
        }
    }

    if (layered) {
        // Composite the blurred layers from the farthest to the nearest
        // (premultiplied alpha). The in-focus layers only count their part:
        // their color is taken from the full resolution image.
        vec4 color = vec4(0.f);
        float sharp = 0.f;

        for (int i = DOF_LAYER_COUNT - 1; i >= 0; i--) {
            const float layerCoc = layer_coc(i, maxCoc);

            // Number of samples inside the aperture of the layer, clipped by
            // the gathered disc (same units as sampleArea).
            const float apertureArea = max(min(layerCoc * layerCoc * _dof.params.apertureAreaRatio, radius * radius), minCocArea);
            const float taps = apertureArea / sampleArea;

            const vec4 layer = min(layers[i] / taps, vec4(1.f));
            const bool inFocus = abs(layerCoc) < SHARP_LAYER_RADIUS;

            color.rgb = (inFocus ? vec3(0.f) : layer.rgb) + (1.f - layer.a) * color.rgb;
            color.a   = layer.a + (1.f - layer.a) * color.a;
            sharp     = (inFocus ? layer.a : 0.f) + (1.f - layer.a) * sharp;
        }

        // The layers do not hold what is hidden behind the foreground:
        // normalize by the total coverage.
        const float coverage = max(color.a, 1e-6f);

        o_background = vec4(color.rgb / coverage, sharp / coverage);
        o_foreground = vec4(0.f);
    }
    else {
        o_background = vec4(
            (background.a > 0.f) ? background.rgb / background.a : center.rgb,
            1.f
        );

        // The coverage is underestimated inside large foreground areas (the
        // outer ring only half covers): a foreground pixel is opaque.
        const float centerAlpha = clamp(-cocCenter + FOREGROUND_THRESHOLD, 0.f, 1.f);

        o_foreground = vec4(
            (foreground.a > 0.f) ? foreground.rgb / foreground.a : vec3(0.f),
            clamp(max(foregroundCoverage, centerAlpha), 0.f, 1.f)
        );
    }
}
