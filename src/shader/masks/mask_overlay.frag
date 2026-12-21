#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/masks/mask_overlay.h"
#include "masks/local_masks.glsl"


const vec4 OVERLAY_COLOR = vec4(1.0, 0.1, 0.1, 0.55);


// Shows a mask over the image, for the user to edit it.
void main()
{
    o_color = OVERLAY_COLOR;
    o_color.a *= localMaskWeight(_localMasks.params.overlay, gl_FragCoord.xy);
}
