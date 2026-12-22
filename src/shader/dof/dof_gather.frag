#version 450 core

layout(location = 0) in vec2 i_uv;

layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_masks;

#include "bindings/dof/dof_gather.h"
#include "dof/dof_common.glsl"


// Bokeh filter at the processing resolution, with the layered rendering of
// the occlusion-aware bokeh literature (e.g. "Dr. Bokeh", Sheng et al.,
// CVPR 2024).
//
// The scene is sliced into layerCount layers of CoC. Each layer is blurred
// with the aperture shape of its own CoC, then the layers are composited from
// the farthest to the nearest: the blurred edges of a foreground object let
// the background show through. What the image does not show (behind the
// foreground) comes from a second layer of the image, the background
// reconstructed by dof_background.frag. Beyond its reach, the composite is
// normalized by its total coverage.
//
// The samples lie on concentric rings of 8, 16, 24... samples (uniform
// density), at least ringSpacing pixels apart, up to maxRings rings.
//
// Output:
// - o_color: rgb = blurred color without the in focus layers, a = part of
//   the in focus layers, taken from the full resolution image.
// - o_masks: depth and space masks of the channels 0 to 3 (see
//   DepthOfFieldParams::masksType), blurred with the image, without the in
//   focus layers: their part of the mask comes from the full resolution
//   ZBuffer (see local_masks.glsl).


// Layers whose CoC is under this radius (processing resolution pixels) are
// taken as in focus.
const float SHARP_LAYER_RADIUS = 1.f;


// Signed CoC radius of a layer, from the nearest (index 0) to the farthest.
// The middle layer is in focus. The layers are denser near the focus, where
// the eye is the most sensitive to the blur size.
float layer_coc(int layer, int centerLayer, float maxCoc)
{
    const float t = float(layer - centerLayer) / float(centerLayer);
    return sign(t) * t * t * maxCoc;
}


// Coverage of the depth and space masks blurred with the image, for the
// log2 of a depth: depthRangeCoverage() (see masks/depth_range.glsl) of the
// four masks at once, 0 for the channels without mask.
vec4 masks_coverage(float logDepth, mat4 shapes)
{
    if (logDepth <= SKY_LOG_DEPTH) {
        return vec4(equal(_dof.params.masksType, vec4(LOCAL_MASK_SPACE)));
    }

    const vec4 d = vec4(logDepth);

    return vec4(equal(_dof.params.masksType, vec4(LOCAL_MASK_DEPTH)))
        * smoothstep(shapes[0] - shapes[2], shapes[0], d)
        * (1.f - smoothstep(shapes[1], shapes[1] + shapes[2], d));
}


// Continuous layer position of a CoC: the layer weights are a linear
// interpolation between the two closest layers.
float layer_position(float coc, int centerLayer, float maxCoc)
{
    const float t = sign(coc) * sqrt(min(abs(coc) / maxCoc, 1.f));
    return clamp(float(centerLayer) * (1.f + t), 0.f, float(2 * centerLayer));
}


void main()
{
    const ivec2 size = textureSize(i_image, 0);
    const vec2 texelSize = 1.f / vec2(size);
    const ivec2 pixel = ivec2(gl_FragCoord.xy);
    const float cocCenter = texelFetch(i_image, pixel, 0).a;

    // Largest CoC which can reach this pixel: the max CoC of the 3x3
    // neighboring tiles (tiles are at least as large as the CoC limit).
    const ivec2 tile = pixel / int(_dof.params.tileSize);
    const ivec2 tilesMax = textureSize(i_tiles, 0) - 1;

    float radius = 0.f;

    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            radius = max(radius, texelFetch(i_tiles, clamp(tile + ivec2(x, y), ivec2(0), tilesMax), 0).r);
        }
    }

    // Nothing blurry around: the pixel is in focus.
    if (radius < 0.5f) {
        o_color = vec4(0.f, 0.f, 0.f, 1.f);
        o_masks = vec4(0.f);
        return;
    }

    const int nRings = clamp(int(ceil(radius / _dof.params.ringSpacing)), 1, int(_dof.params.maxRings));
    const float ringSpacing = radius / float(nRings);

    // Each sample stands for an equal part of the disc of the given radius
    // (areas are divided by PI, it cancels out).
    const int nSamples = 1 + 4 * nRings * (nRings + 1);
    const float sampleArea = radius * radius / float(nSamples);

    // A sample smaller than the sample spacing still covers its own area.
    const float minCocArea = 0.25f * ringSpacing * ringSpacing;

    // An in focus layer still covers this pixel's own sample.
    const float minLayerRadius = 0.5f * ringSpacing;

    const float maxCoc = _dof.params.maxRadius / _dof.params.downscale;
    const int centerLayer = (int(_dof.params.layerCount) - 1) / 2;
    const int lastLayer = 2 * centerLayer;

    // The arrays are the slowest part of the shader: they are only accessed
    // when needed.
    const bool hasMasks = any(greaterThanEqual(_dof.params.masksType, vec4(0.f)));

    // Shapes of the masks: one vec4 per value instead of one per mask.
    const mat4 masksShapes = transpose(mat4(
        _dof.params.masksShape[0], _dof.params.masksShape[1],
        _dof.params.masksShape[2], _dof.params.masksShape[3]
    ));

    // Accumulators: rgb = sum of colors in the layer, a = sum of weights.
    // Hidden: part of the in focus layers from the background hidden behind
    // the visible image, rgb = sum of colors, a = sum of weights.
    // Masks: sum of the weighted masks coverages, without the visible samples
    // of the in focus layers.
    vec4 layers[DOF_MAX_LAYER_COUNT];
    vec4 layersHidden[DOF_MAX_LAYER_COUNT];
    vec4 layersMasks[DOF_MAX_LAYER_COUNT];

    for (int i = 0; i <= lastLayer; i++) {
        layers[i] = vec4(0.f);
        layersHidden[i] = vec4(0.f);
    }

    if (hasMasks) {
        for (int i = 0; i <= lastLayer; i++) {
            layersMasks[i] = vec4(0.f);
        }
    }

    for (int iRing = 0; iRing <= nRings; iRing++) {
        const float r = float(iRing) * ringSpacing;
        const int nRingSamples = max(8 * iRing, 1);

        // Rotate every other ring by half a step to break the alignment.
        const float angleOffset = 0.5f * float(iRing & 1);

        for (int iSample = 0; iSample < nRingSamples; iSample++) {
            const float angle = 2.f * PI * (float(iSample) + angleOffset) / float(nRingSamples);
            const vec2 uv = i_uv + r * vec2(cos(angle), sin(angle)) * texelSize;

            // Nearest CoC and depth: an interpolation between an object and
            // what is behind it would put the object in a layer between the
            // two, at a depth where it is not.
            const ivec2 texel = clamp(ivec2(uv * vec2(size)), ivec2(0), size - 1);
            const vec2 hidden = texelFetch(i_backgroundDepth, texel, 0).rg;

            // Extent of the sample's aperture shape toward this pixel (the
            // opposite direction of the offset).
            const float shape = aperture_radius(angle + PI, _dof.params);

            float visiblePosition = 0.f;

            // The visible sample, then the background hidden behind it, if
            // any, with the weight of its guess (see dof_background.frag).
            for (int k = 0; k < 2; k++) {
                const bool isHidden = (k == 1);

                if (isHidden && hidden.y == 0.f) {
                    break;
                }

                const vec4 hiddenSample = isHidden ? texelFetch(i_background, texel, 0) : vec4(0.f);
                const float sampleCoc = isHidden ? hiddenSample.a : texelFetch(i_image, texel, 0).a;

                // The sample belongs to the two layers closest to its CoC.
                const float position = layer_position(sampleCoc, centerLayer, maxCoc);

                // A background as blurred as the object in front of it stays
                // under the object in the same layers.
                if (isHidden && abs(position - visiblePosition) < 1.f) {
                    break;
                }

                visiblePosition = position;

                const int layer = min(int(position), lastLayer - 1);
                const float weight = position - float(layer);

                // Blur of each layer with its own aperture: the sample counts
                // when this pixel is inside the aperture of the layer.
                const vec2 layerCoc = abs(vec2(layer_coc(layer, centerLayer, maxCoc), layer_coc(layer + 1, centerLayer, maxCoc)));
                const vec2 layerRadius = max(layerCoc * shape, vec2(minLayerRadius));
                const vec2 coverage = clamp((layerRadius - r) / ringSpacing + 0.5f, 0.f, 1.f);
                const vec2 w = vec2(1.f - weight, weight) * coverage * (isHidden ? hidden.y : 1.f);

                // Most of the samples do not reach this pixel.
                if (w.x + w.y <= 0.f) {
                    continue;
                }

                const vec4 sampleColor = vec4(isHidden ? hiddenSample.rgb : textureLod(i_image, uv, 0.f).rgb, 1.f);
                const bvec2 inFocus = lessThan(layerCoc, vec2(SHARP_LAYER_RADIUS));

                layers[layer]     += sampleColor * w.x;
                layers[layer + 1] += sampleColor * w.y;

                if (isHidden && any(inFocus)) {
                    layersHidden[layer]     += sampleColor * w.x;
                    layersHidden[layer + 1] += sampleColor * w.y;
                }

                if (hasMasks && (isHidden || !all(inFocus))) {
                    const vec4 sampleMasks = masks_coverage(isHidden ? hidden.x : texelFetch(i_depth, texel, 0).r, masksShapes);

                    if (isHidden || !inFocus.x) {
                        layersMasks[layer] += sampleMasks * w.x;
                    }

                    if (isHidden || !inFocus.y) {
                        layersMasks[layer + 1] += sampleMasks * w.y;
                    }
                }
            }
        }
    }

    // Composite the blurred layers from the farthest to the nearest
    // (premultiplied alpha). The in focus layers only count their part:
    // their color is taken from the full resolution image, but the one of
    // the hidden background, which the image does not have.
    vec4 color = vec4(0.f);
    float sharp = 0.f;
    vec4 masks = vec4(0.f);

    for (int i = lastLayer; i >= 0; i--) {
        const float layerCoc = layer_coc(i, centerLayer, maxCoc);

        // Number of samples inside the aperture of the layer, clipped by the
        // gathered disc (same units as sampleArea).
        const float apertureArea = max(min(layerCoc * layerCoc * _dof.params.apertureAreaRatio, radius * radius), minCocArea);
        const float taps = apertureArea / sampleArea;

        // A layer covers at most the whole pixel. The colors are not clamped:
        // the highlights go well over 1.
        const float scale = 1.f / max(layers[i].a, taps);

        const vec4 layer = layers[i] * scale;
        const bool inFocus = abs(layerCoc) < SHARP_LAYER_RADIUS;
        const vec4 hidden = inFocus ? layersHidden[i] * scale : vec4(0.f);

        color.rgb = (inFocus ? hidden.rgb : layer.rgb) + (1.f - layer.a) * color.rgb;
        color.a   = layer.a + (1.f - layer.a) * color.a;
        sharp     = (inFocus ? layer.a - hidden.a : 0.f) + (1.f - layer.a) * sharp;

        if (hasMasks) {
            masks = layersMasks[i] * scale + (1.f - layer.a) * masks;
        }
    }

    // Where the hidden background is missing (beyond the reach of its
    // reconstruction), normalize by the total coverage.
    const float coverage = max(color.a, 1e-6f);

    o_color = vec4(color.rgb / coverage, sharp / coverage);
    o_masks = masks / coverage;
}
