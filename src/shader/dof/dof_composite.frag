#version 450 core

layout(location = 0) in vec2 i_uv;

layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_depth;

#include "bindings/dof/dof_composite.h"


// Composites the blurred layers, upscaled from the processing resolution,
// with the sharp full resolution image.
//
// Also writes the ZBuffer of the masks applied after the depth of field (see
// local_masks.glsl):
// - r: raw depth of the pixel, as the ZBuffer;
// - g: sharp part of the pixel, taken from the full resolution image, where
//   the masks take the weight of the pixel itself. The rest comes from the
//   blurred masks (see dof_masks.frag).
void main()
{
    const ivec2 p = ivec2(gl_FragCoord.xy);

    const vec3 sharp = texelFetch(i_image, p, 0).rgb;
    const vec4 blurred = texture(i_blurred, i_uv);

    // The layers are already composited, alpha is the coverage of the in
    // focus layers where the sharp image shows through.
    o_color = vec4(blurred.rgb + blurred.a * sharp, 1.f);

    o_depth = vec4(texelFetch(i_zbuffer, p, 0).r, blurred.a, 0.f, 0.f);
}
