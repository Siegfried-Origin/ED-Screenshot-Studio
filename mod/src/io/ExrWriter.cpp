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


namespace
{
    // Does not copy the value
    EXRAttribute makeAttribute(const char* name, const char* type, const void* value, size_t size)
    {
        EXRAttribute attribute = {};
        std::snprintf(attribute.name, sizeof(attribute.name), "%s", name);
        std::snprintf(attribute.type, sizeof(attribute.type), "%s", type);
        attribute.value = (unsigned char*)const_cast<void*>(value);
        attribute.size = (int)size;

        return attribute;
    }
}


bool ExrWriter::write(
    const std::filesystem::path& path,
    uint32_t width, uint32_t height,
    const std::vector<float>& rgb,
    const std::vector<float>& depth,
    const ImageMetadata& metadata,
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

    // The values must stay in memory until the file is written
    const std::string date = metadata.getLocalDate();
    const float utcOffset = metadata.getUtcOffset();
    std::vector<EXRAttribute> attributes;

    if (!metadata.software.empty()) {
        attributes.push_back(makeAttribute("software", "string", metadata.software.data(), metadata.software.size()));
    }

    if (!date.empty()) {
        attributes.push_back(makeAttribute("capDate", "string", date.data(), date.size()));
        attributes.push_back(makeAttribute("utcOffset", "float", &utcOffset, sizeof(utcOffset)));
    }

    if (!metadata.camera.empty()) {
        attributes.push_back(makeAttribute("edScreenshotCamera", "string", metadata.camera.data(), metadata.camera.size()));
    }

    header.custom_attributes = attributes.data();
    header.num_custom_attributes = (int)attributes.size();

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
