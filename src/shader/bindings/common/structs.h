#ifndef STRUCTS_BINDING_H
#define STRUCTS_BINDING_H

#ifdef __cplusplus

#include <glm/glm.hpp>

using vec2 = glm::vec2;
using vec3 = glm::vec3;
using vec4 = glm::vec4;

using mat3 = glm::mat3;
using mat4 = glm::mat4;

using uint = uint32_t;

#else

#endif // __cplusplus

struct PostProcessParams
{
    vec4 exposure;
    vec4 gamma;
    float bloomFactor;
};


#endif // STRUCTS_BINDING_H