#ifndef DOF_LAYERS_GLSL
#define DOF_LAYERS_GLSL

#include "dof/dof_common.glsl"


// Bokeh filter at the processing resolution, with the layered rendering of
// the occlusion-aware bokeh literature (e.g. "Dr. Bokeh", Sheng et al.,
// CVPR 2024). Shared by dof_gather.frag, which blurs the image, and
// dof_masks.frag, which blurs the local masks with the same weights. The
// shader must include bindings/dof/dof_gather.h or dof_masks.h first.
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
// density), at least ringSpacing pixels apart, up to maxRings rings:
//
//     LayeredGather gather;
//
//     if (layered_gather(uv, ringSpacing, gather)) {
//         for (int iRing = 0; iRing <= gather.nRings; iRing++) {
//             for (int iSample = 0; iSample < ring_samples(iRing); iSample++) {
//                 const LayeredTap tap = layered_tap(gather, iRing, iSample);
//                 float visiblePosition = 0.f;
//
//                 for (int k = 0; k < 2; k++) {
//                     LayeredSample s;
//
//                     if (layered_sample(gather, tap, k == 1, visiblePosition, s)) {
//                         // Add the sample to s.layer and s.layer + 1.
//                     }
//                 }
//             }
//         }
//     }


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


// Number of samples of a ring.
int ring_samples(int iRing)
{
    return max(8 * iRing, 1);
}


// Sampling of the disc around a pixel.
struct LayeredGather
{
    vec2 uv;

    // Largest CoC which can reach the pixel.
    float radius;

    int nRings;
    float ringSpacing;

    // Each sample stands for an equal part of the disc of the given radius
    // (areas are divided by PI, it cancels out).
    float sampleArea;

    // A sample smaller than the sample spacing still covers its own area.
    float minCocArea;

    // An in focus layer still covers this pixel's own sample.
    float minLayerRadius;

    float maxCoc;
    int centerLayer;
    int lastLayer;
};


// Sampling of the disc around a pixel, with rings at least ringSpacing
// pixels apart. false when nothing blurry is around: the pixel is in focus.
bool layered_gather(vec2 uv, float ringSpacing, out LayeredGather gather)
{
    const ivec2 pixel = ivec2(uv * vec2(textureSize(i_image, 0)));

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

    gather.uv = uv;
    gather.radius = radius;
    gather.nRings = clamp(int(ceil(radius / ringSpacing)), 1, int(_dof.params.maxRings));
    gather.ringSpacing = radius / float(gather.nRings);
    gather.sampleArea = radius * radius / float(1 + 4 * gather.nRings * (gather.nRings + 1));
    gather.minCocArea = 0.25f * gather.ringSpacing * gather.ringSpacing;
    gather.minLayerRadius = 0.5f * gather.ringSpacing;
    gather.maxCoc = _dof.params.maxRadius / _dof.params.downscale;
    gather.centerLayer = (int(_dof.params.layerCount) - 1) / 2;
    gather.lastLayer = 2 * gather.centerLayer;

    return radius >= 0.5f;
}


// Position of a sample of the disc.
struct LayeredTap
{
    vec2 uv;
    ivec2 texel;

    // Distance to the pixel.
    float r;

    // Extent of the sample's aperture shape toward the pixel.
    float shape;

    // Depth and weight of the hidden background (see dof_background.frag).
    vec2 hidden;
};


LayeredTap layered_tap(LayeredGather gather, int iRing, int iSample)
{
    LayeredTap tap;

    const ivec2 size = textureSize(i_image, 0);

    // Rotate every other ring by half a step to break the alignment.
    const float angleOffset = 0.5f * float(iRing & 1);
    const float angle = 2.f * PI * (float(iSample) + angleOffset) / float(ring_samples(iRing));

    tap.r = float(iRing) * gather.ringSpacing;
    tap.uv = gather.uv + tap.r * vec2(cos(angle), sin(angle)) / vec2(size);

    // Nearest CoC and depth: an interpolation between an object and what is
    // behind it would put the object in a layer between the two, at a depth
    // where it is not.
    tap.texel = clamp(ivec2(tap.uv * vec2(size)), ivec2(0), size - 1);
    tap.hidden = texelFetch(i_backgroundDepth, tap.texel, 0).rg;

    // The opposite direction of the offset.
    tap.shape = aperture_radius(angle + PI, _dof.params);

    return tap;
}


// Part of a tap in the layers: the visible sample, then the background
// hidden behind it, if any, with the weight of its guess.
struct LayeredSample
{
    bool isHidden;

    // The sample belongs to the two layers closest to its CoC: layer and
    // layer + 1, with these weights.
    int layer;
    vec2 w;

    // Whether these two layers are in focus.
    bvec2 inFocus;
};


// false when the sample does not reach the pixel. visiblePosition: layer
// position of the visible sample, set by the visible sample, then read by the
// hidden one.
bool layered_sample(LayeredGather gather, LayeredTap tap, bool isHidden, inout float visiblePosition, out LayeredSample s)
{
    s.isHidden = isHidden;

    if (isHidden && tap.hidden.y == 0.f) {
        return false;
    }

    const float coc = isHidden ? texelFetch(i_background, tap.texel, 0).a : texelFetch(i_image, tap.texel, 0).a;
    const float position = layer_position(coc, gather.centerLayer, gather.maxCoc);

    // A background as blurred as the object in front of it stays under the
    // object in the same layers.
    if (isHidden && abs(position - visiblePosition) < 1.f) {
        return false;
    }

    visiblePosition = position;

    s.layer = min(int(position), gather.lastLayer - 1);
    const float weight = position - float(s.layer);

    // Blur of each layer with its own aperture: the sample counts when the
    // pixel is inside the aperture of the layer.
    const vec2 layerCoc = abs(vec2(
        layer_coc(s.layer,     gather.centerLayer, gather.maxCoc),
        layer_coc(s.layer + 1, gather.centerLayer, gather.maxCoc)
    ));

    const vec2 layerRadius = max(layerCoc * tap.shape, vec2(gather.minLayerRadius));
    const vec2 coverage = clamp((layerRadius - tap.r) / gather.ringSpacing + 0.5f, 0.f, 1.f);

    s.w = vec2(1.f - weight, weight) * coverage * (isHidden ? tap.hidden.y : 1.f);
    s.inFocus = lessThan(layerCoc, vec2(SHARP_LAYER_RADIUS));

    // Most of the samples do not reach the pixel.
    return s.w.x + s.w.y > 0.f;
}


// Scale of the sums of a layer, from their sum of weights: a layer covers at
// most the whole pixel.
float layer_scale(LayeredGather gather, int layer, float weights)
{
    const float layerCoc = layer_coc(layer, gather.centerLayer, gather.maxCoc);

    // Number of samples inside the aperture of the layer, clipped by the
    // gathered disc (same units as sampleArea).
    const float apertureArea = max(min(layerCoc * layerCoc * _dof.params.apertureAreaRatio, gather.radius * gather.radius), gather.minCocArea);
    const float taps = apertureArea / gather.sampleArea;

    return 1.f / max(weights, taps);
}


bool layer_in_focus(LayeredGather gather, int layer)
{
    return abs(layer_coc(layer, gather.centerLayer, gather.maxCoc)) < SHARP_LAYER_RADIUS;
}


#endif // DOF_LAYERS_GLSL
