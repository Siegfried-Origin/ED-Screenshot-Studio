#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/dof/dof_composite.h"
#include "dof/dof_common.glsl"


// Composites the blurred layers, upscaled from the processing resolution,
// with the sharp full resolution image.
void main()
{
    const ivec2 p = ivec2(gl_FragCoord.xy);

    const vec3 sharp = texelFetch(i_image, p, 0).rgb;
    const float coc = circle_of_confusion(texelFetch(i_zbuffer, p, 0).r, _dof.params);

    const vec4 background = texture(i_background, i_uv);
    const vec4 foreground = texture(i_foreground, i_uv);
    const vec3 highlights = texture(i_scatter, i_uv).rgb;

    vec3 color;

    if (_dof.params.layered > 0.5f) {
        // The layers are already composited, alpha is the coverage of the
        // in focus layer where the sharp image shows through.
        color = background.rgb + background.a * sharp;
    } else {
        // Small CoC keep the full resolution details, the blurred layer takes
        // over once the blur is larger than its pixels.
        const float blur = clamp((abs(coc) - 0.5f) / _dof.params.downscale, 0.f, 1.f);

        color = mix(sharp, background.rgb, blur);
        color = mix(color, foreground.rgb, foreground.a);
    }

    o_color = vec4(color + highlights, 1.f);
}
