#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_edges;

#include <bindings/smaa/smaa_edge_detection.h>

#define SMAA_RT_METRICS vec4(1.0 / vec2(textureSize(i_image, 0)), vec2(textureSize(i_image, 0)))
#include <smaa/smaa_common.glsl>

#include <common/srgb.glsl>
#include <common/zbuffer.glsl>


// Ratio between the depths of two pixels, in log2, from which they belong to
// different objects.
const float DEPTH_EDGE_THRESHOLD = 0.05;


// SMAA edge detection expects perceptual values, where a given difference has
// the same visual weight everywhere: the sRGB encoding. The input image is
// linear HDR: over the SDR white, a logarithm of the same slope takes over, for
// the edges between two highlights to stay visible whatever the exposure.
vec3 perceptual(vec3 color)
{
	const vec3 sdr = encodeSRGB(clamp(color, 0.0, 1.0));
	const vec3 highlights = (1.055 / 2.4) * log(max(color, vec3(1.0)));

	return sdr + highlights;
}


vec3 fetchPerceptual(vec2 uv)
{
	return perceptual(SMAASamplePoint(i_image, uv).rgb);
}


float maxComponent(vec3 v)
{
	return max(max(v.r, v.g), v.b);
}


// Same as SMAACalculatePredicatedThreshold, on the ratio of the depths: the
// raw ones of the ZBuffer go from 1e-1 to 1e-14, a difference between them only
// makes sense relatively to their own magnitude.
vec2 predicatedThreshold(vec2 texcoord, vec4 offset[3])
{
	const float D     = log_depth(SMAASamplePoint(i_depth, texcoord).r);
	const float Dleft = log_depth(SMAASamplePoint(i_depth, offset[0].xy).r);
	const float Dtop  = log_depth(SMAASamplePoint(i_depth, offset[0].zw).r);

	const vec2 edges = step(DEPTH_EDGE_THRESHOLD, abs(D - vec2(Dleft, Dtop)));

	return SMAA_PREDICATION_SCALE * SMAA_THRESHOLD * (1.0 - SMAA_PREDICATION_STRENGTH * edges);
}


// Same as SMAAColorEdgeDetectionPS (first pass), with perceptual values and
// depth predication when the image has a depth
void main()
{
	vec4 offset[3];
	SMAAEdgeDetectionVS(i_uv, offset);

	// Calculate the threshold
	const vec2 threshold =
		(_smaa.params.useDepth != 0)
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
