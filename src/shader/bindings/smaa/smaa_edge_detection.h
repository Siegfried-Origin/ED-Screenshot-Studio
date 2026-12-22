#ifndef SHADER_BINDINGS_SMAA_EDGE_DETECTION_H
#define SHADER_BINDINGS_SMAA_EDGE_DETECTION_H


#define SET_IMAGE 0
#include <bindings/common/set_combined_image_sampler.h>

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif


#define SET_DEPTH 1
#include <bindings/common/set_combined_image_sampler.h>

#ifndef __cplusplus
layout(set = SET_DEPTH, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_depth;
#endif


struct SMAAEdgeDetectionParams
{
    // 1 when the image has a depth.
    int useDepth;
};

#ifndef __cplusplus
layout(push_constant) uniform _PushConstants {
    SMAAEdgeDetectionParams params;
} _smaa;
#endif


#endif // SHADER_BINDINGS_SMAA_EDGE_DETECTION_H
