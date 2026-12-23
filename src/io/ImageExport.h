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

        // Removes the transparent borders of the image.
        bool trim = false;
    };

    // Size of an image once reduced to the given longest side (0: unchanged).
    void fitLongEdge(uint32_t& width, uint32_t& height, uint32_t longEdge);

    // True for the formats storing the transparency of an image.
    bool supportsTransparency(const std::filesystem::path& filepath);

    // Multiplies or divides the colors of an RGBA image by its alpha. An image
    // must be premultiplied to be filtered.
    void premultiplyAlpha(std::vector<float>& rgba);
    void unpremultiplyAlpha(std::vector<float>& rgba);

    // Removes the borders of an RGBA image which are fully transparent. Leaves
    // a fully transparent image untouched.
    void trimTransparentBorders(std::vector<float>& rgba, uint32_t& width, uint32_t& height);

    // Converts an sRGB encoded RGBA image to a linear, premultiplied one.
    std::vector<float> decodeSRGB(const std::vector<uint16_t>& rgba);

    // Reduces a linear, premultiplied RGBA image to fit in the given size, and
    // converts it to an sRGB encoded one, not premultiplied. width and height
    // are updated.
    std::vector<uint8_t> reduceToSRGB(
        std::vector<float> rgba,
        uint32_t& width, uint32_t& height,
        uint32_t maxWidth, uint32_t maxHeight
    );

    // Resizes, sharpens and writes a linear, premultiplied RGBA image in [0, 1]
    // as an sRGB encoded file. The format depends on the file extension. An
    // image which is not opaque is written with its alpha channel, or over
    // white when the format has none.
    void exportImage(
        const std::filesystem::path& filepath,
        std::vector<float> rgba,
        uint32_t width, uint32_t height,
        const ExportOptions& options
    );
}
