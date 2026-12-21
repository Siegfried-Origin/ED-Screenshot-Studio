#version 450 core

layout(location = 0) out vec2 o_offset;
layout(location = 1) flat out vec4 o_highlight;

#include "bindings/dof/dof_scatter.h"


// One instance per pixel of the highlights image, drawn as a triangle strip
// of 4 vertices: a square around the pixel, as large as its CoC. Pixels
// without highlight collapse to an empty square.
void main()
{
    const ivec2 size = textureSize(i_highlights, 0);
    const ivec2 pixel = ivec2(gl_InstanceIndex % size.x, gl_InstanceIndex / size.x);

    const vec4 highlight = texelFetch(i_highlights, pixel, 0);

    // One more pixel around the aperture for its antialiased edge.
    const float extent = (highlight.r + highlight.g + highlight.b > 0.f) ? abs(highlight.a) + 1.f : 0.f;

    const vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.f - 1.f;

    o_offset = corner * extent;
    o_highlight = highlight;

    gl_Position = vec4((vec2(pixel) + 0.5f + o_offset) / vec2(size) * 2.f - 1.f, 0.f, 1.f);
}
