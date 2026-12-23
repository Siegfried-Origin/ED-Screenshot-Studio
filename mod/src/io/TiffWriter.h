#pragma once

#include "ImageMetadata.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>


// Minimal writer for 32-bit float TIFF files, deflate compressed.
// Each page is stored as a separate directory: readers that only look at the
// first page (e.g. Lightroom) see the color image, the depth goes next.
struct TiffWriter
{
    struct Page
    {
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t channels = 0;     // 3 (RGB) or 1 (grayscale)
        const float* data = nullptr; // Interleaved, width * height * channels values
        std::string name;          // Optional page name, e.g. "ZBuffer"
        ImageMetadata metadata;    // The camera is in the private tag 65211
    };

    static bool write(const std::filesystem::path& path, const std::vector<Page>& pages);
};
