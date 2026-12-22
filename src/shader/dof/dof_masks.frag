#version 450 core

layout(location = 0) in vec2 i_uv;

layout(location = 0) out vec4 o_masks;

#include "bindings/dof/dof_masks.h"
#include "dof/dof_layers.glsl"
#include "masks/mask_shapes.glsl"


// Local masks blurred with the image, so they follow the blurred objects:
// the weights of four channels of DepthOfFieldMasksParams, gathered with the
// weights of the bokeh filter of the image (see dof_layers.glsl). Rendered
// apart from the image: changing a mask does not blur the image again.
//
// Output: weights of the four channels without the in focus layers, whose
// part of the masks comes from the full resolution (see local_masks.glsl).


// Weights of the four channels at a sample, before their inversion and their
// amount.
vec4 masks_weights(LayeredTap tap, bool isHidden)
{
    const float logDepth = isHidden ? tap.hidden.x : texelFetch(i_depth, tap.texel, 0).r;

    // Center of the texel in the full resolution image, where the masks are
    // described.
    const vec2 position = (vec2(tap.texel) + 0.5f) * _dof.params.downscale;

    vec4 weights = vec4(0.f);

    for (int c = 0; c < 4; c++) {
        const int channel = _group.params.firstChannel + c;

        if (channel >= _masks.params.count) {
            break;
        }

        const LocalMaskParams mask = _masks.params.masks[channel];

        switch (mask.type) {
            case LOCAL_MASK_SPACE:
            case LOCAL_MASK_DEPTH:
                weights[c] = depthRangeCoverage(logDepth, mask);
                break;

            case LOCAL_MASK_LINEAR:
                weights[c] = linearMask(position, mask);
                break;

            case LOCAL_MASK_RADIAL:
                weights[c] = radialMask(position, mask);
                break;

            case LOCAL_MASK_BRUSH:
                weights[c] = texelFetch(i_brushMasks, clamp(ivec2(position), ivec2(0), textureSize(i_brushMasks, 0) - 1), 0)[mask.channel];
                break;
        }
    }

    return weights;
}


void main()
{
    LayeredGather gather;

    if (!layered_gather(i_uv, _dof.params.ringSpacing * _group.params.ringSpacingScale, gather)) {
        o_masks = vec4(0.f);
        return;
    }

    // Accumulators: sum of the weights of the samples in each layer, and sum
    // of their weighted masks, without the visible samples of the in focus
    // layers.
    float layers[DOF_MAX_LAYER_COUNT];
    vec4 layersMasks[DOF_MAX_LAYER_COUNT];

    for (int i = 0; i <= gather.lastLayer; i++) {
        layers[i] = 0.f;
        layersMasks[i] = vec4(0.f);
    }

    for (int iRing = 0; iRing <= gather.nRings; iRing++) {
        for (int iSample = 0; iSample < ring_samples(iRing); iSample++) {
            const LayeredTap tap = layered_tap(gather, iRing, iSample);

            float visiblePosition = 0.f;

            for (int k = 0; k < 2; k++) {
                LayeredSample s;

                if (!layered_sample(gather, tap, k == 1, visiblePosition, s)) {
                    continue;
                }

                layers[s.layer]     += s.w.x;
                layers[s.layer + 1] += s.w.y;

                // The hidden background is not in the full resolution image.
                const bvec2 blurred = bvec2(s.isHidden || !s.inFocus.x, s.isHidden || !s.inFocus.y);

                if (any(blurred)) {
                    const vec4 weights = masks_weights(tap, s.isHidden);

                    layersMasks[s.layer]     += weights * (blurred.x ? s.w.x : 0.f);
                    layersMasks[s.layer + 1] += weights * (blurred.y ? s.w.y : 0.f);
                }
            }
        }
    }

    // Composite the layers from the farthest to the nearest, as the image.
    vec4 masks = vec4(0.f);
    float coverage = 0.f;

    for (int i = gather.lastLayer; i >= 0; i--) {
        const float scale = layer_scale(gather, i, layers[i]);
        const float layer = layers[i] * scale;

        masks    = layersMasks[i] * scale + (1.f - layer) * masks;
        coverage = layer + (1.f - layer) * coverage;
    }

    o_masks = masks / max(coverage, 1e-6f);
}
