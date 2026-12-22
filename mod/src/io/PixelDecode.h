#pragma once

#include <cstdint>
#include <vector>


// Formats of the game's render targets that we read back
enum class PixelFormat
{
    Unknown,
    R11G11B10Float, // HDR scene color
    D32Float,
    D32FloatS8X24,  // Scene depth: 32-bit float depth + 8-bit stencil + 24 unused bits
    Rgbz32Float     // HD capture result: RGB float + depth float in the 4th channel
};


// Texture content copied from the GPU, rows tightly packed
struct RawImage
{
    uint32_t width = 0;
    uint32_t height = 0;
    PixelFormat format = PixelFormat::Unknown;
    std::vector<uint8_t> data;

    bool empty() const { return data.empty(); }
};


struct PixelDecode
{
    static uint32_t getBytesPerPixel(PixelFormat format);

    static void decodeR11G11B10Float(uint32_t packed, float& r, float& g, float& b);

    // Converts a color image to interleaved RGB floats
    static bool hasDepth(PixelFormat format);

    static bool decodeColor(const RawImage& image, std::vector<float>& rgb);

    // Extracts the float depth of a depth image, or of a color image holding
    // the depth (raw reverse-Z values)
    static bool decodeDepth(const RawImage& image, std::vector<float>& depth);
};
