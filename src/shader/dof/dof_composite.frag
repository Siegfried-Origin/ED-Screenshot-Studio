#version 450 core

layout(location = 0) in vec2 i_uv;

layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_depth;

#include "bindings/dof/dof_composite.h"


// Composites the blurred layers, upscaled from the processing resolution,
// with the sharp full resolution image.
//
// Also writes the ZBuffer of the masks applied after the depth of field (see
// local_masks.glsl), with the depth and space masks blurred with the image:
// - r: raw depth of the pixel, as the ZBuffer;
// - g, b: blurred masks of the channels 0 and 1, 2 and 3, as two halfs each
//   (packHalf2x16), without the sharp part of the pixel;
// - a: minus the sharp part of the pixel, taken from the full resolution
//   image, where the masks use the depth of the pixel (a = 1 for a plain
//   ZBuffer, which tells the two apart).
void main()
{
    const ivec2 p = ivec2(gl_FragCoord.xy);

    const vec3 sharp = texelFetch(i_image, p, 0).rgb;
    const vec4 blurred = texture(i_blurred, i_uv);
    const vec4 masks = texture(i_masks, i_uv);

    // The layers are already composited, alpha is the coverage of the in
    // focus layers where the sharp image shows through.
    o_color = vec4(blurred.rgb + blurred.a * sharp, 1.f);

    o_depth = vec4(
        texelFetch(i_zbuffer, p, 0).r,
        uintBitsToFloat(packHalf2x16(masks.rg)),
        uintBitsToFloat(packHalf2x16(masks.ba)),
        -blurred.a
    );
}
