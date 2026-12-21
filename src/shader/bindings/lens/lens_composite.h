#ifndef SHADER_BINDINGS_LENS_COMPOSITE_H
#define SHADER_BINDINGS_LENS_COMPOSITE_H


#include "../common/structs.h"

#define SET_IMAGE 0
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif

#define SET_SPIKES 1
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_SPIKES, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_spikes;
#endif

#define SET_HALATION 2
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_HALATION, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_halation;
#endif

#define SET_PARAMS 3
#include "../common/set_uniform_buffer.h"

#ifndef __cplusplus
layout(set = SET_PARAMS, binding = BINDING_UNIFORM) uniform _Params {
    LensParams params;
} _lens;
#endif


#endif // SHADER_BINDINGS_LENS_COMPOSITE_H
