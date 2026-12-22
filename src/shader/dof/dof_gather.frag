#version 450 core

layout(location = 0) in vec2 i_uv;

layout(location = 0) out vec4 o_color;

#include "bindings/dof/dof_gather.h"
#include "dof/dof_layers.glsl"


// Bokeh filter of the image at the processing resolution, see
// dof_layers.glsl.
//
// Output: rgb = blurred color without the in focus layers, a = part of the in
// focus layers, taken from the full resolution image.
void main()
{
    LayeredGather gather;

    if (!layered_gather(i_uv, _dof.params.ringSpacing, gather)) {
        o_color = vec4(0.f, 0.f, 0.f, 1.f);
        return;
    }

    // Accumulators: rgb = sum of colors in the layer, a = sum of weights.
    // Hidden: part of the in focus layers from the background hidden behind
    // the visible image, rgb = sum of colors, a = sum of weights.
    vec4 layers[DOF_MAX_LAYER_COUNT];
    vec4 layersHidden[DOF_MAX_LAYER_COUNT];

    for (int i = 0; i <= gather.lastLayer; i++) {
        layers[i] = vec4(0.f);
        layersHidden[i] = vec4(0.f);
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

                const vec4 sampleColor = vec4(s.isHidden ? texelFetch(i_background, tap.texel, 0).rgb : textureLod(i_image, tap.uv, 0.f).rgb, 1.f);

                layers[s.layer]     += sampleColor * s.w.x;
                layers[s.layer + 1] += sampleColor * s.w.y;

                if (s.isHidden && any(s.inFocus)) {
                    layersHidden[s.layer]     += sampleColor * s.w.x;
                    layersHidden[s.layer + 1] += sampleColor * s.w.y;
                }
            }
        }
    }

    // Composite the blurred layers from the farthest to the nearest
    // (premultiplied alpha). The in focus layers only count their part:
    // their color is taken from the full resolution image, but the one of
    // the hidden background, which the image does not have. The colors are
    // not clamped: the highlights go well over 1.
    vec4 color = vec4(0.f);
    float sharp = 0.f;

    for (int i = gather.lastLayer; i >= 0; i--) {
        const float scale = layer_scale(gather, i, layers[i].a);

        const vec4 layer = layers[i] * scale;
        const bool inFocus = layer_in_focus(gather, i);
        const vec4 hidden = inFocus ? layersHidden[i] * scale : vec4(0.f);

        color.rgb = (inFocus ? hidden.rgb : layer.rgb) + (1.f - layer.a) * color.rgb;
        color.a   = layer.a + (1.f - layer.a) * color.a;
        sharp     = (inFocus ? layer.a - hidden.a : 0.f) + (1.f - layer.a) * sharp;
    }

    // Where the hidden background is missing (beyond the reach of its
    // reconstruction), normalize by the total coverage.
    const float coverage = max(color.a, 1e-6f);

    o_color = vec4(color.rgb / coverage, sharp / coverage);
}
