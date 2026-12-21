#ifndef SHADER_BINDINGS_BRUSH_STROKES_H
#define SHADER_BINDINGS_BRUSH_STROKES_H


#include "../common/structs.h"


#define SET_SEGMENTS 0
#include "../common/set_storage_buffer.h"

#ifndef __cplusplus
layout(set = SET_SEGMENTS, binding = BINDING_STORAGE) readonly buffer _Segments {
    BrushSegment segments[];
} i_strokes;
#endif


struct BrushStrokesParams
{
    // Size of the masks, in pixels.
    vec2 size;

    // 1 when the strokes erase the mask, 0 when they paint it.
    int erase;
};

#ifndef __cplusplus
layout(push_constant) uniform _Params {
    BrushStrokesParams params;
} _brush;
#endif


#endif // SHADER_BINDINGS_BRUSH_STROKES_H
