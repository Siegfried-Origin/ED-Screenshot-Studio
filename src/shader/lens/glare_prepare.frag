#version 450 core

layout(location = 0) in vec2 i_uv;
layout(location = 0) out vec4 o_color;

#include "bindings/lens/glare_prepare.h"
#include "common/color_transform.glsl"


// The brightest sources, such as a sun, are far over the others: their
// luminance is softly limited to this value.
const float MAX_LUMINANCE = 16.0;


// Light sources of the image, at a reduced resolution: part of the color over
// the threshold, with its luminance in alpha. All the pixels are read: a star
// often covers a single one.
void main()
{
    const int downscale = _lens.params.glareDownscale;
    const float threshold = _lens.params.glareThreshold;

    const ivec2 maxPixel = textureSize(i_image, 0) - 1;
    const ivec2 origin = ivec2(gl_FragCoord.xy) * downscale;

    vec4 sum = vec4(0.0);

    for (int y = 0; y < downscale; ++y) {
        for (int x = 0; x < downscale; ++x) {
            const vec3 color = max(texelFetch(i_image, min(origin + ivec2(x, y), maxPixel), 0).rgb, 0.0);

            const float Y = calc_Y(color);
            const float excess = max(Y - threshold, 0.0);
            const float light = excess * MAX_LUMINANCE / (MAX_LUMINANCE + excess);

            sum += vec4(color * (light / max(Y, 1e-6)), light);
        }
    }

    o_color = sum / float(downscale * downscale);
}
