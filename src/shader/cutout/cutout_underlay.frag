#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/cutout/cutout_underlay.h"
#include "common/srgb.glsl"
#include "cutout/cutout_layers.glsl"


// Adds the outline and the background of a cutout to a final image, below the
// subject and the rest of the image. Blending multiplies the target by the
// alpha of this shader before adding its color.
void main()
{
    const vec2 coverage = texelFetch(i_coverage, ivec2(gl_FragCoord.xy), 0).rg;

    const CutoutLayers layers = cutoutLayers(coverage, _cutout.params);

    vec3 outline    = _cutout.params.outlineColor.rgb;
    vec3 background = _cutout.params.backgroundColor.rgb;

    if (_underlay.params.linearTarget != 0) {
        outline    = decodeSRGB(outline);
        background = decodeSRGB(background);
    }

    const float opacity = cutoutOpacity(layers);

    if (opacity <= 0.0) {
        o_color = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    // The color of the target is not multiplied by its alpha: the parts of the
    // layers must add up to 1.
    o_color.rgb = (layers.outline * outline + layers.background * background) / opacity;
    o_color.a   = (layers.subject + layers.rest) / opacity;
}
