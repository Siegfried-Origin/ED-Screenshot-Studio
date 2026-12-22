#version 450 core

layout(location = 0) in vec2 i_uv;

layout(location = 0) out vec4 o_color;
layout(location = 1) out vec4 o_depth;

#include "bindings/dof/dof_composite.h"
#include "dof/dof_common.glsl"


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
// - a: minus the sharp part of the pixel, taken from the full resolution
//   image, where the masks smooth the depth edges as for a plain ZBuffer
//   (a = 1, which tells the two apart).
//
// The edges are relative to the object of the processing resolution pixel,
// which may be another one than the full resolution pixel's object (the
// foreground has priority when downscaling). Then the blurred part of that
// object is an edge over this pixel, and the edges at this pixel's depth are
// not.
void main()
{
    const ivec2 p = ivec2(gl_FragCoord.xy);

    const vec3 sharp = texelFetch(i_image, p, 0).rgb;
    const vec4 blurred = texture(i_blurred, i_uv);
    const vec2 edges = texture(i_edges, i_uv).rg;

    // The layers are already composited, alpha is the coverage of the in
    // focus layers where the sharp image shows through.
    o_color = vec4(blurred.rgb + blurred.a * sharp, 1.f);

    const float logDepth = log_depth(texelFetch(i_zbuffer, p, 0).r);
    const float referenceLogDepth = texelFetch(i_depth, ivec2(i_uv * vec2(textureSize(i_depth, 0))), 0).r;
    const float otherObject = depth_edge(logDepth, referenceLogDepth);

    // Edges relative to the reference object, without this pixel's object.
    const float edgesDepth = (edges.g > 0.f) ? edges.r / edges.g : 0.f;
    const float edgesCoverage = edges.g * depth_edge(edgesDepth, logDepth);

    // Blurred part of the reference object, out of the sharp part (which
    // is this pixel's) and of the edges.
    const float referenceCoverage = otherObject * clamp(1.f - edges.g - blurred.a, 0.f, 1.f);

    // Only one depth is kept for the edges: the one which covers the most.
    const bool reference = referenceCoverage > edgesCoverage;

    o_depth = vec4(
        texelFetch(i_zbuffer, p, 0).r,
        reference ? referenceLogDepth : edgesDepth,
        edgesCoverage + referenceCoverage,
        -blurred.a
    );
}
