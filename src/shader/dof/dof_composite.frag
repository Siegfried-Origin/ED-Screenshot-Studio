#version 450 core

layout(location = 0) in vec2 i_uv;

layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_depth;

#include "bindings/dof/dof_composite.h"


// Composites the blurred layers, upscaled from the processing resolution,
// with the sharp full resolution image.
//
// Also writes the ZBuffer of the masks applied after the depth of field (see
// local_masks.glsl): the blurred edges of an object spread over the pixels
// around it, whose depth does not describe them (a foreground object over
// the background, the background seen through the edges of an object). A
// depth mask uses the depth of these edges on their coverage, so it follows
// the blurred objects instead of making a halo around them.
// - r: raw depth of the pixel, as the ZBuffer;
// - g: log2 of the depth of the blurred edges over the pixel;
// - b: coverage of these edges;
// - a: 0, which tells this image from a plain ZBuffer (a = 1).
void main()
{
    const ivec2 p = ivec2(gl_FragCoord.xy);

    const vec3 sharp = texelFetch(i_image, p, 0).rgb;
    const vec4 blurred = texture(i_blurred, i_uv);
    const vec2 edges = texture(i_edges, i_uv).rg;

    // The layers are already composited, alpha is the coverage of the in
    // focus layers where the sharp image shows through.
    o_color = vec4(blurred.rgb + blurred.a * sharp, 1.f);

    o_depth = vec4(
        texelFetch(i_zbuffer, p, 0).r,
        (edges.g > 0.f) ? edges.r / edges.g : 0.f,
        edges.g,
        0.f
    );
}
