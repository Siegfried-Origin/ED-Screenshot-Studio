#version 450 core

layout(location = 0) in vec2 i_position;
layout(location = 1) flat in int i_segment;

layout(location = 0) out vec4 o_masks;

#include "bindings/masks/brush_strokes.h"


// The segments are blended with max() when painting: they add up to a
// continuous stroke, whatever their number and the speed of the mouse. An
// erasing stroke is the opposite: min() with what it leaves. The channels of
// the other masks get the neutral value of the blending.
void main()
{
    const BrushSegment segment = i_strokes.segments[i_segment];

    // Distance to the segment
    const vec2  axis = segment.to - segment.from;
    const float t    = clamp(dot(i_position - segment.from, axis) / max(dot(axis, axis), 1e-6), 0.0, 1.0);
    const float d    = distance(i_position, segment.from + t * axis);

    // Never sharper than one pixel
    const float edge     = max(segment.feather * segment.radius, 1.0);
    const float coverage = 1.0 - smoothstep(segment.radius - edge, segment.radius, d);

    const float value = segment.flow * coverage;

    if (_brush.params.erase != 0) {
        o_masks = vec4(1.0);
        o_masks[segment.channel] = 1.0 - value;
    }
    else {
        o_masks = vec4(0.0);
        o_masks[segment.channel] = value;
    }
}
