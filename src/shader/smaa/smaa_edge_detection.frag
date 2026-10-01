#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_edges;

#include <bindings/smaa/smaa_edge_detection.h>

#define SMAA_RT_METRICS vec4(1.0 / vec2(textureSize(i_image, 0)), vec2(textureSize(i_image, 0)))
#define SMAA_THRESHOLD (_smaa.params.threshold)
#include <smaa/smaa_common.glsl>


// SMAA edge detection expects perceptual values where a given difference has
// the same visual weight everywhere. The input image is linear HDR and its
// final exposure is unknown at this stage: a logarithmic encoding keeps the
// contrast of the highlights (a saturating curve such as Reinhard flattens
// them so edges in bright areas fall below the threshold). log2(1 + c) maps
// [0, 1] to [0, 1], matching the SDR range the thresholds are designed for.
vec3 perceptual(vec3 color)
{
	return log2(1.0 + max(color, vec3(0.0)));
}


vec3 fetchPerceptual(vec2 uv)
{
	return perceptual(SMAASamplePoint(i_image, uv).rgb);
}


float maxComponent(vec3 v)
{
	return max(max(v.r, v.g), v.b);
}


// Same as SMAACalculatePredicatedThreshold but using a relative depth
// difference: robust to both linear and reversed / hyperbolic depth buffers.
vec2 predicatedThreshold(vec2 texcoord, vec4 offset[3])
{
	const float D     = SMAASamplePoint(i_depth, texcoord).r;
	const float Dleft = SMAASamplePoint(i_depth, offset[0].xy).r;
	const float Dtop  = SMAASamplePoint(i_depth, offset[0].zw).r;

	const vec2 neighbours = vec2(Dleft, Dtop);
	const vec2 delta = abs(D - neighbours) / max(max(vec2(abs(D)), abs(neighbours)), vec2(1e-6));
	const vec2 edges = step(_smaa.params.predicationThreshold, delta);

	return SMAA_PREDICATION_SCALE * SMAA_THRESHOLD * (1.0 - SMAA_PREDICATION_STRENGTH * edges);
}


// Same as SMAAColorEdgeDetectionPS (first pass), with perceptual values and
// depth predication when a depth buffer is available
void main()
{
	vec4 offset[3];
	SMAAEdgeDetectionVS(i_uv, offset);

	// Calculate the threshold
	const vec2 threshold =
		(_smaa.params.usePredication != 0u)
		? predicatedThreshold(i_uv, offset)
		: vec2(SMAA_THRESHOLD, SMAA_THRESHOLD);

	// Calculate color deltas
	vec4 delta;
	const vec3 C = fetchPerceptual(i_uv);

	const vec3 Cleft = fetchPerceptual(offset[0].xy);
	delta.x = maxComponent(abs(C - Cleft));

	const vec3 Ctop = fetchPerceptual(offset[0].zw);
	delta.y = maxComponent(abs(C - Ctop));

	// We do the usual threshold
	vec2 edges = step(threshold, delta.xy);

	// Then discard if there is no edge
	if (dot(edges, vec2(1.0, 1.0)) == 0.0) {
		discard;
	}

	// Calculate right and bottom deltas
	const vec3 Cright = fetchPerceptual(offset[1].xy);
	delta.z = maxComponent(abs(C - Cright));

	const vec3 Cbottom = fetchPerceptual(offset[1].zw);
	delta.w = maxComponent(abs(C - Cbottom));

	// Calculate the maximum delta in the direct neighborhood
	vec2 maxDelta = max(delta.xy, delta.zw);

	// Calculate left-left and top-top deltas
	const vec3 Cleftleft = fetchPerceptual(offset[2].xy);
	delta.z = maxComponent(abs(Cleft - Cleftleft));

	const vec3 Ctoptop = fetchPerceptual(offset[2].zw);
	delta.w = maxComponent(abs(Ctop - Ctoptop));

	// Calculate the final maximum delta
	maxDelta = max(maxDelta.xy, delta.zw);
	const float finalDelta = max(maxDelta.x, maxDelta.y);

	// Local contrast adaptation
	edges.xy *= step(finalDelta, SMAA_LOCAL_CONTRAST_ADAPTATION_FACTOR * delta.xy);

	o_edges = vec4(edges, 0.0, 0.0);
}
