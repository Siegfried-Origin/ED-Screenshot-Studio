#include "PixelDecode.h"

#include <cstring>
#include <limits>


namespace
{
    // Unsigned float with a 5-bit exponent above its mantissa, as in the
    // DXGI_FORMAT_R11G11B10_FLOAT channels: its fields are moved to their place
    // in a 32-bit float
    float expandSmallFloat(uint32_t bits, uint32_t mantissaBits)
    {
        constexpr uint32_t MAX_EXPONENT = 31;
        constexpr uint32_t BIAS_DIFFERENCE = 127 - 15;

        const uint32_t exponent = bits >> mantissaBits;
        const uint32_t mantissa = bits - (exponent << mantissaBits);

        if (exponent == 0) {
            // Zero and denormals: multiples of the smallest value
            return (float)mantissa / (float)(1u << (14 + mantissaBits));
        }

        if (exponent == MAX_EXPONENT) {
            return mantissa != 0 ?
                std::numeric_limits<float>::quiet_NaN() :
                std::numeric_limits<float>::infinity();
        }

        const uint32_t expanded = ((exponent + BIAS_DIFFERENCE) << 23) | (mantissa << (23 - mantissaBits));

        float value;
        std::memcpy(&value, &expanded, sizeof(value));

        return value;
    }
}


uint32_t PixelDecode::getBytesPerPixel(PixelFormat format)
{
    switch (format) {
        case PixelFormat::R11G11B10Float:
        case PixelFormat::D32Float:
            return 4;
        case PixelFormat::D32FloatS8X24:
            return 8;
        case PixelFormat::Rgbz32Float:
            return 16;
        default:
            return 0;
    }
}


void PixelDecode::decodeR11G11B10Float(uint32_t packed, float& r, float& g, float& b)
{
    // From the lowest bit: red and green on 11 bits, blue on 10
    r = expandSmallFloat(packed & 0x7FF, 6);
    g = expandSmallFloat((packed >> 11) & 0x7FF, 6);
    b = expandSmallFloat(packed >> 22, 5);
}


bool PixelDecode::hasDepth(PixelFormat format)
{
    return format == PixelFormat::D32Float ||
        format == PixelFormat::D32FloatS8X24 ||
        format == PixelFormat::Rgbz32Float;
}


bool PixelDecode::decodeColor(const RawImage& image, std::vector<float>& rgb)
{
    if (image.format != PixelFormat::R11G11B10Float && image.format != PixelFormat::Rgbz32Float) {
        return false;
    }

    const uint32_t bytesPerPixel = getBytesPerPixel(image.format);
    const size_t numPixels = (size_t)image.width * image.height;

    if (image.data.size() < bytesPerPixel * numPixels) {
        return false;
    }

    rgb.resize(3 * numPixels);

    if (image.format == PixelFormat::Rgbz32Float) {
        for (size_t i = 0; i < numPixels; i++) {
            std::memcpy(&rgb[3 * i], &image.data[bytesPerPixel * i], 3 * sizeof(float));
        }

        return true;
    }

    for (size_t i = 0; i < numPixels; i++) {
        uint32_t packed;
        std::memcpy(&packed, &image.data[bytesPerPixel * i], sizeof(packed));

        decodeR11G11B10Float(packed, rgb[3 * i + 0], rgb[3 * i + 1], rgb[3 * i + 2]);
    }

    return true;
}


bool PixelDecode::decodeDepth(const RawImage& image, std::vector<float>& depth)
{
    if (!hasDepth(image.format)) {
        return false;
    }

    // The depth is the first 32-bit float of the texel, or the 4th for RGBZ
    const uint32_t bytesPerPixel = getBytesPerPixel(image.format);
    const size_t depthOffset = image.format == PixelFormat::Rgbz32Float ? 3 * sizeof(float) : 0;
    const size_t numPixels = (size_t)image.width * image.height;

    if (image.data.size() < bytesPerPixel * numPixels) {
        return false;
    }

    depth.resize(numPixels);

    for (size_t i = 0; i < numPixels; i++) {
        std::memcpy(&depth[i], &image.data[bytesPerPixel * i + depthOffset], sizeof(float));
    }

    return true;
}
