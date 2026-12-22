#version 450 core

layout(location = 0) in vec2 i_uv;

layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_edges;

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
// - o_edges: blurred edges of the other objects than this pixel's one, which
//   its depth does not describe (see dof_composite.frag): r = log2 of their
//   depth premultiplied by their coverage, g = their coverage.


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
    const float ownLogDepth = texelFetch(i_depth, pixel, 0).r;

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
        o_edges = vec4(0.f);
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

    // Accumulators: rgb = sum of colors in the layer, a = sum of weights.
    // Edges: samples of other objects than this pixel's one, x = sum of
    // weights, y = log2 depth of the nearest one. Several objects can share
    // a layer (a planet and the sky): an average of their depths would be a
    // depth between them, where none is.
    // Hidden: part of the layer from the background hidden behind the
    // visible image, rgb = sum of colors, a = sum of weights.
    vec4 layers[DOF_MAX_LAYER_COUNT];
    vec2 layersEdges[DOF_MAX_LAYER_COUNT];
    vec4 layersHidden[DOF_MAX_LAYER_COUNT];

    for (int i = 0; i <= lastLayer; i++) {
        layers[i] = vec4(0.f);
        layersEdges[i] = vec2(0.f, SKY_LOG_DEPTH);
        layersHidden[i] = vec4(0.f);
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
            // any (see dof_background.frag).
            for (int k = 0; k < 2; k++) {
                const bool isHidden = (k == 1);

                if (isHidden && hidden.y == 0.f) {
                    break;
                }

                const vec4 hiddenSample = isHidden ? texelFetch(i_background, texel, 0) : vec4(0.f);
                const vec3 sampleColor = isHidden ? hiddenSample.rgb : textureLod(i_image, uv, 0.f).rgb;
                const float sampleCoc = isHidden ? hiddenSample.a : texelFetch(i_image, texel, 0).a;
                const float logDepth = isHidden ? hidden.x : texelFetch(i_depth, texel, 0).r;
                const float edge = depth_edge(logDepth, ownLogDepth);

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
                for (int i = layer; i <= layer + 1; i++) {
                    const float layerRadius = max(abs(layer_coc(i, centerLayer, maxCoc)) * shape, minLayerRadius);
                    const float coverage = clamp((layerRadius - r) / ringSpacing + 0.5f, 0.f, 1.f);
                    const float w = ((i == layer) ? 1.f - weight : weight) * coverage;

                    layers[i] += vec4(sampleColor, 1.f) * w;

                    if (isHidden) {
                        layersHidden[i] += vec4(sampleColor, 1.f) * w;
                    }

                    // The masks keep one depth for the edges: the hidden
                    // background, a guess, would mix the objects behind.
                    if (!isHidden && w * edge > 0.f) {
                        layersEdges[i] = vec2(layersEdges[i].x + w * edge, max(layersEdges[i].y, logDepth));
                    }
                }
            }
        }
    }

    // Composite the blurred layers from the farthest to the nearest
    // (premultiplied alpha). The in focus layers only count their part:
    // their color is taken from the full resolution image, but the one of
    // the hidden background, which the image does not have.
    float layersAlpha[DOF_MAX_LAYER_COUNT];

    vec4 color = vec4(0.f);
    float sharp = 0.f;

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
        const vec4 hidden = layersHidden[i] * scale;
        const bool inFocus = abs(layerCoc) < SHARP_LAYER_RADIUS;

        color.rgb = (inFocus ? hidden.rgb : layer.rgb) + (1.f - layer.a) * color.rgb;
        color.a   = layer.a + (1.f - layer.a) * color.a;
        sharp     = (inFocus ? layer.a - hidden.a : 0.f) + (1.f - layer.a) * sharp;

        layersAlpha[i] = layer.a;
    }

    // Blurred edges of the other objects than this pixel's one, which its
    // depth does not describe: the edges of a foreground object over this
    // pixel, or the background seen through the edges of this pixel's
    // object. Each layer weighs its part of the composite (its coverage times
    // the transmittance of the layers in front of it) times the part of its
    // samples which are other objects.
    float layersPart[DOF_MAX_LAYER_COUNT];

    float transmittance = 1.f;
    float edgesCoverage = 0.f;
    int dominantLayer = 0;

    for (int i = 0; i <= lastLayer; i++) {
        const float edgesPart = (layers[i].a > 0.f) ? layersEdges[i].x / layers[i].a : 0.f;

        layersPart[i] = layersAlpha[i] * transmittance * edgesPart;
        transmittance *= 1.f - layersAlpha[i];
        edgesCoverage += layersPart[i];

        if (layersPart[i] > layersPart[dominantLayer]) {
            dominantLayer = i;
        }
    }

    // Depth of the edges: the one of the layer which weighs the most.
    const float edgesDepth = layersEdges[dominantLayer].y;

    // Where the hidden background is missing (beyond the reach of its
    // reconstruction), normalize by the total coverage.
    const float coverage = max(color.a, 1e-6f);

    o_color = vec4(color.rgb / coverage, sharp / coverage);
    o_edges = vec4(edgesDepth, 1.f, 0.f, 0.f) * (edgesCoverage / coverage);
}
