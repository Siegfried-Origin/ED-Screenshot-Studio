#version 450 core

layout(location = 0) out vec2 o_position;
layout(location = 1) flat out int o_segment;

#include "bindings/masks/brush_strokes.h"


// One instance per segment, drawn as a triangle strip of 4 vertices: the
// rectangle around the segment, larger by its radius.
void main()
{
    const BrushSegment segment = i_strokes.segments[gl_InstanceIndex];

    const vec2  axis = segment.to - segment.from;
    const float size = length(axis);

    // One more pixel for the antialiased edge
    const vec2 x = ((size > 0.0) ? axis / size : vec2(1.0, 0.0)) * (segment.radius + 1.0);
    const vec2 y = vec2(-x.y, x.x);

    const vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 2.0 - 1.0;

    o_position = ((corner.x < 0.0) ? segment.from : segment.to) + corner.x * x + corner.y * y;
    o_segment  = gl_InstanceIndex;

    gl_Position = vec4(o_position / _brush.params.size * 2.0 - 1.0, 0.0, 1.0);
}
