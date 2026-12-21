#pragma once

#include <io/Image.h>

#include <cstdint>
#include <filesystem>
#include <vector>


namespace io
{
    // Sharpening for the screen, compensating for the softening of a resize.
    enum class OutputSharpening : int
    {
        None = 0,
        Low,
        Standard,
        High
    };

    struct ExportOptions
    {
        // Quality of the JPEG files, in [1, 100]
        int jpegQuality = 90;

        // Bits per channel of the PNG and TIFF files: 8 or 16
        int bitDepth = 8;

        // Longest side of the image, in pixels. Larger images are reduced,
        // smaller ones are left as is. 0 keeps the original size.
        uint32_t longEdge = 0;

        OutputSharpening sharpening = OutputSharpening::None;
    };

    // Size of an image once reduced to the given longest side (0: unchanged).
    void fitLongEdge(uint32_t& width, uint32_t& height, uint32_t longEdge);

    // Converts an sRGB encoded RGBA image to a linear RGB one. The alpha channel
    // is dropped.
    std::vector<float> decodeSRGB(const std::vector<uint16_t>& rgba);

    // Resizes, sharpens and writes a linear RGB image in [0, 1] as an sRGB
    // encoded file. The format depends on the file extension.
    void exportImage(
        const std::filesystem::path& filepath,
        std::vector<float> rgb,
        uint32_t width, uint32_t height,
        const ExportOptions& options
    );
}
