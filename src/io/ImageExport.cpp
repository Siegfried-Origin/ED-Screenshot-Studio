#include <io/ImageExport.h>

#include <algorithm>
#include <cmath>
#include <limits>


using namespace io;


namespace {

constexpr size_t CHANNELS = 3;


float srgbToLinear(float v)
{
    return (v <= 0.04045f) ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}


float linearToSRGB(float v)
{
    return (v <= 0.0031308f) ? 12.92f * v : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
}


// Mitchell-Netravali filter (B = C = 1/3), of radius 2. Unlike a Lanczos
// filter, it has no secondary positive lobe, which would draw a visible ring
// around the stars on a dark sky.
float mitchell(float x)
{
    x = std::abs(x);

    if (x < 1.0f) {
        return (7.0f * x * x * x - 12.0f * x * x + 16.0f / 3.0f) / 6.0f;
    }

    if (x < 2.0f) {
        return (-7.0f / 3.0f * x * x * x + 12.0f * x * x - 20.0f * x + 32.0f / 3.0f) / 6.0f;
    }

    return 0.0f;
}


// Source samples contributing to one output sample along an axis.
struct ResampleSpan
{
    std::vector<uint32_t> indices;
    std::vector<float> weights;
};


std::vector<ResampleSpan> resampleSpans(uint32_t srcSize, uint32_t dstSize)
{
    const float scale = (float)srcSize / (float)dstSize;
    const float radius = 2.0f * scale;

    std::vector<ResampleSpan> spans(dstSize);

    for (uint32_t i = 0; i < dstSize; ++i) {
        const float center = ((float)i + 0.5f) * scale - 0.5f;

        const int begin = (int)std::ceil(center - radius);
        const int end   = (int)std::floor(center + radius);

        float sum = 0.0f;

        for (int s = begin; s <= end; ++s) {
            const float weight = mitchell(((float)s - center) / scale);

            spans[i].indices.push_back((uint32_t)std::clamp(s, 0, (int)srcSize - 1));
            spans[i].weights.push_back(weight);
            sum += weight;
        }

        for (float& weight : spans[i].weights) {
            weight /= sum;
        }
    }

    return spans;
}


// Reduces an interleaved image, one axis after the other.
std::vector<float> resize(
    const std::vector<float>& src,
    uint32_t srcWidth, uint32_t srcHeight,
    uint32_t dstWidth, uint32_t dstHeight)
{
    const std::vector<ResampleSpan> columns = resampleSpans(srcWidth, dstWidth);
    const std::vector<ResampleSpan> rows = resampleSpans(srcHeight, dstHeight);

    std::vector<float> narrow((size_t)dstWidth * srcHeight * CHANNELS, 0.0f);

    for (uint32_t y = 0; y < srcHeight; ++y) {
        const float* srcRow = &src[(size_t)y * srcWidth * CHANNELS];
        float* dstRow = &narrow[(size_t)y * dstWidth * CHANNELS];

        for (uint32_t x = 0; x < dstWidth; ++x) {
            const ResampleSpan& span = columns[x];

            for (size_t i = 0; i < span.indices.size(); ++i) {
                for (size_t c = 0; c < CHANNELS; ++c) {
                    dstRow[x * CHANNELS + c] += span.weights[i] * srcRow[span.indices[i] * CHANNELS + c];
                }
            }
        }
    }

    const size_t rowSize = (size_t)dstWidth * CHANNELS;

    std::vector<float> dst(rowSize * dstHeight, 0.0f);

    for (uint32_t y = 0; y < dstHeight; ++y) {
        const ResampleSpan& span = rows[y];
        float* dstRow = &dst[y * rowSize];

        for (size_t i = 0; i < span.indices.size(); ++i) {
            const float* srcRow = &narrow[span.indices[i] * rowSize];

            for (size_t x = 0; x < rowSize; ++x) {
                dstRow[x] += span.weights[i] * srcRow[x];
            }
        }
    }

    return dst;
}


float sharpeningAmount(OutputSharpening sharpening)
{
    switch (sharpening) {
        case OutputSharpening::Low:         return 0.35f;
        case OutputSharpening::Standard:    return 0.7f;
        case OutputSharpening::High:        return 1.2f;
        default:                            return 0.0f;
    }
}


// Unsharp mask on the luma of an sRGB encoded image. The same detail is added
// to the three channels, which does not color the edges.
void sharpen(std::vector<float>& rgb, uint32_t width, uint32_t height, float amount)
{
    // Gaussian of standard deviation 0.7 pixel
    constexpr float CENTER = 0.5811f;
    constexpr float SIDE   = 0.20945f;

    // Limits the halos along the strong edges.
    constexpr float MAX_DETAIL = 0.1f;

    std::vector<float> luma((size_t)width * height);

    for (size_t i = 0; i < luma.size(); ++i) {
        luma[i] = 0.2126f * rgb[CHANNELS * i] + 0.7152f * rgb[CHANNELS * i + 1] + 0.0722f * rgb[CHANNELS * i + 2];
    }

    const auto blurRow = [&](uint32_t x, uint32_t y) {
        const float* row = &luma[(size_t)y * width];

        return SIDE * row[x > 0 ? x - 1 : 0] + CENTER * row[x] + SIDE * row[std::min(x + 1, width - 1)];
    };

    for (uint32_t y = 0; y < height; ++y) {
        const uint32_t above = y > 0 ? y - 1 : 0;
        const uint32_t below = std::min(y + 1, height - 1);

        for (uint32_t x = 0; x < width; ++x) {
            const size_t i = (size_t)y * width + x;

            const float blurred = SIDE * blurRow(x, above) + CENTER * blurRow(x, y) + SIDE * blurRow(x, below);
            const float detail = std::clamp(amount * (luma[i] - blurred), -MAX_DETAIL, MAX_DETAIL);

            for (size_t c = 0; c < CHANNELS; ++c) {
                rgb[CHANNELS * i + c] += detail;
            }
        }
    }
}


template<typename T>
std::vector<T> quantize(const std::vector<float>& values)
{
    constexpr float MAX_VALUE = (float)std::numeric_limits<T>::max();

    std::vector<T> quantized(values.size());

    for (size_t i = 0; i < values.size(); ++i) {
        quantized[i] = (T)std::lround(std::clamp(values[i], 0.0f, 1.0f) * MAX_VALUE);
    }

    return quantized;
}

} // namespace


void io::fitLongEdge(uint32_t& width, uint32_t& height, uint32_t longEdge)
{
    const uint32_t current = std::max(width, height);

    if (longEdge == 0 || current <= longEdge) {
        return;
    }

    const double scale = (double)longEdge / (double)current;

    width  = std::max((uint32_t)std::lround(width * scale), 1u);
    height = std::max((uint32_t)std::lround(height * scale), 1u);
}


std::vector<float> io::decodeSRGB(const std::vector<uint16_t>& rgba)
{
    // One entry per 16 bit value
    std::vector<float> table((size_t)std::numeric_limits<uint16_t>::max() + 1);

    for (size_t i = 0; i < table.size(); ++i) {
        table[i] = srgbToLinear((float)i / (float)std::numeric_limits<uint16_t>::max());
    }

    const size_t numPixels = rgba.size() / 4;

    std::vector<float> rgb(numPixels * CHANNELS);

    for (size_t i = 0; i < numPixels; ++i) {
        for (size_t c = 0; c < CHANNELS; ++c) {
            rgb[CHANNELS * i + c] = table[rgba[4 * i + c]];
        }
    }

    return rgb;
}


void io::exportImage(
    const std::filesystem::path& filepath,
    std::vector<float> rgb,
    uint32_t width, uint32_t height,
    const ExportOptions& options)
{
    uint32_t outWidth  = width;
    uint32_t outHeight = height;

    fitLongEdge(outWidth, outHeight, options.longEdge);

    // Resized in linear light, as the optics of a camera would do.
    if (outWidth != width || outHeight != height) {
        rgb = resize(rgb, width, height, outWidth, outHeight);
    }

    for (float& v : rgb) {
        v = linearToSRGB(std::clamp(v, 0.0f, 1.0f));
    }

    const float amount = sharpeningAmount(options.sharpening);

    if (amount > 0.0f) {
        sharpen(rgb, outWidth, outHeight, amount);
    }

    const std::string ext = lowercaseExtension(filepath);
    const bool supports16Bits = (ext == ".png" || ext == ".tiff" || ext == ".tif");

    if (options.bitDepth == 16 && supports16Bits) {
        Image::save_image_ldr(filepath, quantize<uint16_t>(rgb), outWidth, outHeight);
    }
    else {
        Image::save_image_ldr(filepath, quantize<uint8_t>(rgb), outWidth, outHeight, options.jpegQuality);
    }
}
