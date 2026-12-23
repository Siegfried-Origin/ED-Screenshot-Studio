#pragma once

#include "ImageMetadata.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>


// OpenEXR writer (tinyexr): RGB stored as half floats, the optional depth
// as a full precision "Z" channel. The metadata is in the attributes software,
// capDate, utcOffset and edScreenshotCamera.
struct ExrWriter
{
    static bool write(
        const std::filesystem::path& path,
        uint32_t width, uint32_t height,
        const std::vector<float>& rgb,
        const std::vector<float>& depth,
        const ImageMetadata& metadata,
        std::string& error);
};
