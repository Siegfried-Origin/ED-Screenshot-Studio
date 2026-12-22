#include "ExrWriter.h"

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4702) // Unreachable code in tinyexr
#endif

#define TINYEXR_IMPLEMENTATION
#define TINYEXR_USE_THREAD 1 // Compresses the blocks on all cores
#include <tinyexr.h>

#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <cstdio>
#include <cstring>


bool ExrWriter::write(
    const std::filesystem::path& path,
    uint32_t width, uint32_t height,
    const std::vector<float>& rgb,
    const std::vector<float>& depth,
    const std::string& camera,
    std::string& error)
{
    const size_t numPixels = (size_t)width * height;
    const bool hasDepth = !depth.empty();

    if (numPixels == 0 || rgb.size() < 3 * numPixels || (hasDepth && depth.size() < numPixels)) {
        error = "invalid image size";
        return false;
    }

    // EXR stores channels in separate planes
    std::vector<float> planes[3];

    for (size_t iChannel = 0; iChannel < 3; iChannel++) {
        planes[iChannel].resize(numPixels);

        for (size_t iPx = 0; iPx < numPixels; iPx++) {
            planes[iChannel][iPx] = rgb[3 * iPx + iChannel];
        }
    }

    // Channels must be sorted alphabetically: B, G, R, Z
    const int numChannels = hasDepth ? 4 : 3;
    const char channelNames[4] = { 'B', 'G', 'R', 'Z' };

    float* imagePtr[4] = {
        planes[2].data(),
        planes[1].data(),
        planes[0].data(),
        hasDepth ? const_cast<float*>(depth.data()) : nullptr
    };

    EXRImage image;
    InitEXRImage(&image);

    image.num_channels = numChannels;
    image.images = (unsigned char**)imagePtr;
    image.width = (int)width;
    image.height = (int)height;

    std::vector<EXRChannelInfo> channels(numChannels);
    std::vector<int> pixelTypes(numChannels, TINYEXR_PIXELTYPE_FLOAT);
    std::vector<int> requestedPixelTypes(numChannels, TINYEXR_PIXELTYPE_HALF);

    for (int i = 0; i < numChannels; i++) {
        std::memset(&channels[i], 0, sizeof(EXRChannelInfo));
        channels[i].name[0] = channelNames[i];
    }

    if (hasDepth) {
        // Keep depth at full float precision
        requestedPixelTypes[3] = TINYEXR_PIXELTYPE_FLOAT;
    }

    EXRHeader header;
    InitEXRHeader(&header);

    header.num_channels = numChannels;
    header.channels = channels.data();
    header.pixel_types = pixelTypes.data();
    header.requested_pixel_types = requestedPixelTypes.data();
    header.compression_type = TINYEXR_COMPRESSIONTYPE_ZIP;

    EXRAttribute cameraAttribute = {};

    if (!camera.empty()) {
        std::snprintf(cameraAttribute.name, sizeof(cameraAttribute.name), "edScreenshotCamera");
        std::snprintf(cameraAttribute.type, sizeof(cameraAttribute.type), "string");
        cameraAttribute.value = (unsigned char*)const_cast<char*>(camera.data());
        cameraAttribute.size = (int)camera.size();

        header.custom_attributes = &cameraAttribute;
        header.num_custom_attributes = 1;
    }

    const char* err = nullptr;

    // tinyexr expects UTF-8 file names on Windows
    const int ret = SaveEXRImageToFile(&image, &header, path.u8string().c_str(), &err);

    if (ret != TINYEXR_SUCCESS) {
        error = err ? err : "unknown error";

        if (err) {
            FreeEXRErrorMessage(err);
        }

        return false;
    }

    return true;
}
