#ifndef SHADER_BINDINGS_TO_SRGB_H
#define SHADER_BINDINGS_TO_SRGB_H


#include "common/structs.h"

#define SET_IMAGE 0
#include "common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif

#define SET_PARAMS 1
#include "common/set_uniform_buffer.h"

#ifndef __cplusplus
layout(set = SET_PARAMS, binding = BINDING_UNIFORM) uniform _Params {
    ToneMappingParams params;
} _toneMapping;
#endif


#define SET_FINISHING_PARAMS 2
#include "common/set_uniform_buffer.h"

#ifndef __cplusplus
layout(set = SET_FINISHING_PARAMS, binding = BINDING_UNIFORM) uniform _FinishingParams {
    FinishingParams params;
} _finishing;
#endif


#endif // SHADER_BINDINGS_TO_SRGB_H