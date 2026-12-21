#ifndef SHADER_BINDINGS_HISTOGRAM_H
#define SHADER_BINDINGS_HISTOGRAM_H


// Channels of the histogram, in this order in the output buffer.
#define HISTOGRAM_CHANNEL_RED       0
#define HISTOGRAM_CHANNEL_GREEN     1
#define HISTOGRAM_CHANNEL_BLUE      2
#define HISTOGRAM_CHANNEL_LUMINANCE 3
#define HISTOGRAM_CHANNELS          4

// One bin per 8 bit value.
#define HISTOGRAM_BINS              256

// A workgroup covers a tile of HISTOGRAM_GROUP_WIDTH x HISTOGRAM_GROUP_HEIGHT
// pixels: one column of HISTOGRAM_GROUP_HEIGHT pixels per invocation.
#define HISTOGRAM_GROUP_WIDTH       256
#define HISTOGRAM_GROUP_HEIGHT      64


// Region of the image to count: the crop rectangle, axis-aligned in the
// rotated space (see ImageViewer::CropGeometry). A pixel is counted when its
// center, rotated around the image center, lies inside the rectangle.
struct HistogramParams
{
    float cropMinX;
    float cropMinY;
    float cropMaxX;
    float cropMaxY;

    // Cosine and sine of the rotation.
    float cosAngle;
    float sinAngle;
};


#define SET_IMAGE 0
#include "../common/set_combined_image_sampler.h"

#ifndef __cplusplus
layout(set = SET_IMAGE, binding = BINDING_COMBINED_IMAGE_SAMPLER) uniform sampler2D i_image;
#endif


// HISTOGRAM_CHANNELS x HISTOGRAM_BINS counters, channel after channel. To be
// cleared before the dispatch.
#define SET_HISTOGRAM 1
#include "../common/set_storage_buffer.h"

#ifndef __cplusplus
layout(set = SET_HISTOGRAM, binding = BINDING_STORAGE) buffer _Histogram {
    uint bins[];
} o_histogram;
#endif


#ifndef __cplusplus
layout(push_constant) uniform _Params {
    HistogramParams params;
} _histogram;
#endif


#endif // SHADER_BINDINGS_HISTOGRAM_H
