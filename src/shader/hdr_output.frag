#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/hdr_output.h"
#include "common/srgb.glsl"


// Luminance of the value 1 of scRGB, in nits
const float SCRGB_WHITE = 80.0;

// Largest luminance of the PQ curve, in nits
const float PQ_MAX = 10000.0;

const mat3 M_REC709_TO_REC2020 = mat3(
    0.6274039, 0.0690973, 0.0163914,
    0.3292830, 0.9195404, 0.0880133,
    0.0433131, 0.0113623, 0.8955953
);


// Transfer function of HDR10 (SMPTE ST 2084), from luminances in nits.
vec3 encodePQ(vec3 nits)
{
    const float m1 = 0.1593017578125;
    const float m2 = 78.84375;
    const float c1 = 0.8359375;
    const float c2 = 18.8515625;
    const float c3 = 18.6875;

    const vec3 p = pow(clamp(nits / PQ_MAX, 0.0, 1.0), vec3(m1));

    return pow((c1 + c2 * p) / (1.0 + c3 * p), vec3(m2));
}


void main()
{
    const vec3 encoded = max(texelFetch(i_image, ivec2(gl_FragCoord.xy), 0).rgb, 0.0);
    const vec3 nits = decodeSRGB(encoded) * _output.params.sdrWhite;

    if (_output.params.hdr10 != 0) {
        o_color.rgb = encodePQ(M_REC709_TO_REC2020 * nits);
    }
    else {
        o_color.rgb = nits / SCRGB_WHITE;
    }

    o_color.a = 1.0;
}
