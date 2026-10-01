#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_weights;

#include <bindings/smaa/smaa_blending_weight.h>

#define SMAA_RT_METRICS vec4(1.0 / vec2(textureSize(i_edges, 0)), vec2(textureSize(i_edges, 0)))
#define SMAA_CORNER_ROUNDING (_smaa.params.cornerRounding)
#include <smaa/smaa_common.glsl>


// SMAA blending weight calculation (second pass)
void main()
{
	vec2 pixcoord;
	vec4 offset[3];
	SMAABlendingWeightCalculationVS(i_uv, pixcoord, offset);

	// SMAA 1x: no subsample indices
	o_weights = SMAABlendingWeightCalculationPS(
		i_uv,
		pixcoord,
		offset,
		i_edges,
		i_area,
		i_search,
		vec4(0.0)
	);
}
