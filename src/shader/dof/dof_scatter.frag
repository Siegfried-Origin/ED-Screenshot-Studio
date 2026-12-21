#version 450 core

layout(location = 0) in vec2 i_offset;
layout(location = 1) flat in vec4 i_highlight;

layout(location = 0) out vec4 o_color;

#include "bindings/dof/dof_scatter.h"
#include "dof/dof_common.glsl"


// Highlight sprite: spreads the highlight over the aperture shape scaled by
// its CoC (additive blending), with the same occlusion rules as the gather:
// - a background highlight is hidden by the closer, sharper pixels and by
//   the blurred foreground;
// - a foreground highlight is never occluded.
void main()
{
    const float coc = i_highlight.a;
    const ivec2 pixel = ivec2(gl_FragCoord.xy);

    float radius = abs(coc);
    float visibility = 1.f;

    if (coc > 0.f) {
        radius = min(radius, max(texelFetch(i_image, pixel, 0).a, 0.f));
        visibility = 1.f - texelFetch(i_foreground, pixel, 0).a;
    }

    const float distance = length(i_offset);
    const float shape = aperture_radius(atan(i_offset.y, i_offset.x), _dof.params);
    const float coverage = clamp(radius * shape - distance + 0.5f, 0.f, 1.f);

    // Energy preserving: the highlight is shared by all the pixels of its
    // aperture.
    const float area = max(PI * coc * coc * _dof.params.apertureAreaRatio, 1.f);

    o_color = vec4(i_highlight.rgb * (coverage * visibility / area), 0.f);
}
