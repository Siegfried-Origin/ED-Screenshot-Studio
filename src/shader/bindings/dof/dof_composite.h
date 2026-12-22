#ifndef SHADER_BINDINGS_DOF_COMPOSITE_H
#define SHADER_BINDINGS_DOF_COMPOSITE_H


#include "../common/structs.h"


#define SET_IMAGE 0
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif


#define SET_ZBUFFER 1
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_ZBUFFER, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_zbuffer;
#endif


#define SET_BLURRED 2
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_BLURRED, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_blurred;
#endif


#define SET_EDGES 3
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_EDGES, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_edges;
#endif


#define SET_DEPTH 4
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_DEPTH, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_depth;
#endif


#endif // SHADER_BINDINGS_DOF_COMPOSITE_H
