#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include <bindings/smaa/smaa_neighborhood_blending.h>

#define SMAA_RT_METRICS vec4(1.0 / vec2(textureSize(i_image, 0)), vec2(textureSize(i_image, 0)))
#include <smaa/smaa_common.glsl>


// HDR values are blended in a compressed space (c / (1 + k * luma)) so very
// bright pixels do not dominate the blend and edges stay smooth once
// tonemapped. The result is expanded back to linear HDR afterwards.
//
// The best k is the exposure applied afterwards, but following it would render
// all the effects again with each move of its slider. This one is a compromise
// for the captures, dark and often brightened: against the average of
// supersampled captures, the error is about 40 % lower at 0 and +2 stops.
const float COMPRESSION = 3.0;


float luma(vec3 color)
{
	return max(dot(color, vec3(0.2126, 0.7152, 0.0722)), 0.0);
}


vec4 compress(vec4 color)
{
	return vec4(color.rgb / (1.0 + COMPRESSION * luma(color.rgb)), color.a);
}


vec4 expand(vec4 color)
{
	return vec4(color.rgb / max(1.0 - COMPRESSION * luma(color.rgb), 1e-6), color.a);
}


vec4 fetchCompressed(vec2 uv)
{
	return compress(SMAASampleLevelZeroPoint(i_image, uv));
}


// Same as SMAANeighborhoodBlendingPS (third pass). The reference relies on
// bilinear filtering to interpolate between the pixel and its neighbor; the
// interpolation is done explicitly here, on compressed values.
void main()
{
	vec4 offset;
	SMAANeighborhoodBlendingVS(i_uv, offset);

	// Fetch the blending weights for current pixel
	vec4 a;
	a.x = SMAASample(i_blend, offset.xy).a; // Right
	a.y = SMAASample(i_blend, offset.zw).g; // Top
	a.wz = SMAASample(i_blend, i_uv).xz;    // Bottom / Left

	const vec4 C = SMAASampleLevelZeroPoint(i_image, i_uv);

	// Is there any blending weight with a value greater than 0.0?
	if (dot(a, vec4(1.0, 1.0, 1.0, 1.0)) < 1e-5) {
		o_color = C;
		return;
	}

	const bool h = max(a.x, a.z) > max(a.y, a.w); // max(horizontal) > max(vertical)

	// Calculate the blending offsets
	vec4 blendingOffset = vec4(0.0, a.y, 0.0, a.w);
	vec2 blendingWeight = a.yw;
	SMAAMovc(bvec4(h, h, h, h), blendingOffset, vec4(a.x, 0.0, a.z, 0.0));
	SMAAMovc(bvec2(h, h), blendingWeight, a.xz);
	blendingWeight /= dot(blendingWeight, vec2(1.0, 1.0));

	// Neighbors in the positive (right / bottom) and negative (left / top)
	// directions
	const vec2 dir = h ? vec2(SMAA_RT_METRICS.x, 0.0) : vec2(0.0, SMAA_RT_METRICS.y);

	const vec4 Cc = compress(C);
	const vec4 Cp = fetchCompressed(i_uv + dir);
	const vec4 Cn = fetchCompressed(i_uv - dir);

	// Equivalent of the two bilinear fetches of the reference implementation
	const vec4 samplePositive = mix(Cc, Cp, h ? blendingOffset.x : blendingOffset.y);
	const vec4 sampleNegative = mix(Cc, Cn, h ? blendingOffset.z : blendingOffset.w);

	o_color = expand(blendingWeight.x * samplePositive + blendingWeight.y * sampleNegative);
}
