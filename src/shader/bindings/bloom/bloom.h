#ifndef SHADER_BINDINGS_BLOOM_H
#define SHADER_BINDINGS_BLOOM_H


#define SET_IMAGE 0
#include <bindings/common/set_combined_image_sampler.h>

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif


#define BLOOM_CONSTANT_enableKarisAverage   0
#define BLOOM_CONSTANT_filterRadius         1

#ifndef __cplusplus
layout(constant_id = BLOOM_CONSTANT_enableKarisAverage) const bool  enable_karis_average = false;
layout(constant_id = BLOOM_CONSTANT_filterRadius)       const float filter_radius = 1.f;
#endif


#endif // SHADER_BINDINGS_BLOOM_H