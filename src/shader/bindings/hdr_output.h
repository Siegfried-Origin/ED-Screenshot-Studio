#ifndef SHADER_BINDINGS_HDR_OUTPUT_H
#define SHADER_BINDINGS_HDR_OUTPUT_H


struct HDROutputParams
{
    // Luminance of the SDR white, the value 1 of the image, in nits.
    float sdrWhite;

    // Encoding of the target: not 0 for HDR10 (PQ curve, Rec. 2020 primaries),
    // 0 for scRGB (linear, 1 is 80 nits).
    int hdr10;
};


#define SET_IMAGE 0
#include "common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif


#ifndef __cplusplus
layout(push_constant) uniform _Params {
    HDROutputParams params;
} _output;
#endif


#endif // SHADER_BINDINGS_HDR_OUTPUT_H
