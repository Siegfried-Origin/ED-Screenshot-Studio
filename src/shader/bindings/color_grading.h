#ifndef SHADER_BINDINGS_COLOR_GRADING_H
#define SHADER_BINDINGS_COLOR_GRADING_H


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
    ColorGradingParams params;
} _colorGrading;
#endif


#endif // SHADER_BINDINGS_COLOR_GRADING_H
