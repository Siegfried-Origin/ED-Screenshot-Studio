#include <io/ImageExport.h>
#include <io/Parallel.h>

#include <algorithm>
#include <cmath>
#include <limits>


using namespace io;


namespace {

constexpr size_t CHANNELS = 4;
constexpr size_t COLORS   = 3;
constexpr size_t ALPHA    = 3;


float srgbToLinear(float v)
{
    return (v <= 0.04045f) ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}


float linearToSRGB(float v)
{
    return (v <= 0.0031308f) ? 12.92f * v : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
}


// Calls edit(pixel, index of its first value) for each pixel of an RGBA image,
// from several threads.
template<typename Edit>
void forEachPixel(std::vector<float>& rgba, Edit edit)
{
    parallelFor(rgba.size() / CHANNELS, [&](size_t begin, size_t end) {
        for (size_t i = begin * CHANNELS; i < end * CHANNELS; i += CHANNELS) {
            edit(&rgba[i], i);
        }
    });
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

    parallelFor(srcHeight, [&](size_t begin, size_t end) {
        for (size_t y = begin; y < end; ++y) {
            const float* srcRow = &src[y * srcWidth * CHANNELS];
            float* dstRow = &narrow[y * dstWidth * CHANNELS];

            for (uint32_t x = 0; x < dstWidth; ++x) {
                const ResampleSpan& span = columns[x];

                for (size_t i = 0; i < span.indices.size(); ++i) {
                    for (size_t c = 0; c < CHANNELS; ++c) {
                        dstRow[x * CHANNELS + c] += span.weights[i] * srcRow[span.indices[i] * CHANNELS + c];
                    }
                }
            }
        }
    });

    const size_t rowSize = (size_t)dstWidth * CHANNELS;

    std::vector<float> dst(rowSize * dstHeight, 0.0f);

    parallelFor(dstHeight, [&](size_t begin, size_t end) {
        for (size_t y = begin; y < end; ++y) {
            const ResampleSpan& span = rows[y];
            float* dstRow = &dst[y * rowSize];

            for (size_t i = 0; i < span.indices.size(); ++i) {
                const float* srcRow = &narrow[span.indices[i] * rowSize];

                for (size_t x = 0; x < rowSize; ++x) {
                    dstRow[x] += span.weights[i] * srcRow[x];
                }
            }
        }
    });

    return dst;
}


// Resizes a linear, premultiplied RGBA image, then converts it to an sRGB
// encoded one, not premultiplied.
void resizeAndEncode(
    std::vector<float>& rgba,
    uint32_t width, uint32_t height,
    uint32_t outWidth, uint32_t outHeight)
{
    // Resized in linear light, as the optics of a camera would do.
    if (outWidth != width || outHeight != height) {
        rgba = resize(rgba, width, height, outWidth, outHeight);

        // The filter goes slightly out of range along the edges.
        for (size_t i = ALPHA; i < rgba.size(); i += CHANNELS) {
            rgba[i] = std::clamp(rgba[i], 0.0f, 1.0f);
        }
    }

    unpremultiplyAlpha(rgba);

    forEachPixel(rgba, [](float* pixel, size_t) {
        for (size_t c = 0; c < COLORS; ++c) {
            pixel[c] = linearToSRGB(std::clamp(pixel[c], 0.0f, 1.0f));
        }
    });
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


// Unsharp mask on the luma of an sRGB encoded RGBA image, not premultiplied. The
// same detail is added to the three channels, which does not color the edges.
// The transparent pixels do not count: they would draw a line along the edges.
void sharpen(std::vector<float>& rgba, uint32_t width, uint32_t height, float amount)
{
    // Gaussian of standard deviation 0.7 pixel
    constexpr float CENTER = 0.5811f;
    constexpr float SIDE   = 0.20945f;

    // Limits the halos along the strong edges.
    constexpr float MAX_DETAIL = 0.1f;

    std::vector<float> luma((size_t)width * height);
    std::vector<float> weightedLuma(luma.size());
    std::vector<float> alpha(luma.size());

    for (size_t i = 0; i < luma.size(); ++i) {
        const float* pixel = &rgba[CHANNELS * i];

        luma[i]         = 0.2126f * pixel[0] + 0.7152f * pixel[1] + 0.0722f * pixel[2];
        alpha[i]        = pixel[ALPHA];
        weightedLuma[i] = luma[i] * alpha[i];
    }

    for (uint32_t y = 0; y < height; ++y) {
        const uint32_t above = y > 0 ? y - 1 : 0;
        const uint32_t below = std::min(y + 1, height - 1);

        for (uint32_t x = 0; x < width; ++x) {
            const uint32_t left  = x > 0 ? x - 1 : 0;
            const uint32_t right = std::min(x + 1, width - 1);

            const auto blur = [&](const std::vector<float>& values) {
                const auto blurRow = [&](uint32_t iRow) {
                    const float* row = &values[(size_t)iRow * width];

                    return SIDE * row[left] + CENTER * row[x] + SIDE * row[right];
                };

                return SIDE * blurRow(above) + CENTER * blurRow(y) + SIDE * blurRow(below);
            };

            const size_t i = (size_t)y * width + x;

            if (alpha[i] <= 0.0f) {
                continue;
            }

            const float blurred = blur(weightedLuma) / blur(alpha);
            const float detail = std::clamp(amount * (luma[i] - blurred), -MAX_DETAIL, MAX_DETAIL);

            for (size_t c = 0; c < COLORS; ++c) {
                rgba[CHANNELS * i + c] += detail;
            }
        }
    }
}


bool isOpaque(const std::vector<float>& rgba)
{
    // Half of a 16 bit step
    constexpr float OPAQUE_ALPHA = 1.0f - 0.5f / 65535.0f;

    for (size_t i = ALPHA; i < rgba.size(); i += CHANNELS) {
        if (rgba[i] < OPAQUE_ALPHA) {
            return false;
        }
    }

    return true;
}


std::vector<float> dropAlpha(const std::vector<float>& rgba)
{
    const size_t numPixels = rgba.size() / CHANNELS;

    std::vector<float> rgb(numPixels * COLORS);

    for (size_t i = 0; i < numPixels; ++i) {
        std::copy_n(&rgba[i * CHANNELS], COLORS, &rgb[i * COLORS]);
    }

    return rgb;
}


template<typename T>
std::vector<T> quantize(const std::vector<float>& values)
{
    constexpr float MAX_VALUE = (float)std::numeric_limits<T>::max();

    std::vector<T> quantized(values.size());

    parallelFor(values.size(), [&](size_t begin, size_t end) {
        for (size_t i = begin; i < end; ++i) {
            quantized[i] = (T)std::lround(std::clamp(values[i], 0.0f, 1.0f) * MAX_VALUE);
        }
    });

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


bool io::supportsTransparency(const std::filesystem::path& filepath)
{
    const std::string ext = lowercaseExtension(filepath);

    return ext == ".png" || ext == ".tiff" || ext == ".tif" || ext == ".exr";
}


void io::premultiplyAlpha(std::vector<float>& rgba)
{
    forEachPixel(rgba, [](float* pixel, size_t) {
        for (size_t c = 0; c < COLORS; ++c) {
            pixel[c] *= pixel[ALPHA];
        }
    });
}


void io::unpremultiplyAlpha(std::vector<float>& rgba)
{
    forEachPixel(rgba, [](float* pixel, size_t) {
        const float alpha = pixel[ALPHA];

        for (size_t c = 0; c < COLORS; ++c) {
            pixel[c] = (alpha > 0.0f) ? pixel[c] / alpha : 0.0f;
        }
    });
}


void io::trimTransparentBorders(std::vector<float>& rgba, uint32_t& width, uint32_t& height)
{
    // A lower alpha is written as 0 in an 8 bit file.
    constexpr float MIN_ALPHA = 0.5f / 255.0f;

    uint32_t left = width, right = 0;
    uint32_t top = height, bottom = 0;

    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            if (rgba[((size_t)y * width + x) * CHANNELS + ALPHA] >= MIN_ALPHA) {
                left   = std::min(left, x);
                right  = std::max(right, x + 1);
                top    = std::min(top, y);
                bottom = std::max(bottom, y + 1);
            }
        }
    }

    if (left >= right) {
        return;
    }

    const uint32_t outWidth  = right - left;
    const uint32_t outHeight = bottom - top;

    std::vector<float> trimmed((size_t)outWidth * outHeight * CHANNELS);

    for (uint32_t y = 0; y < outHeight; ++y) {
        std::copy_n(
            &rgba[((size_t)(top + y) * width + left) * CHANNELS],
            (size_t)outWidth * CHANNELS,
            &trimmed[(size_t)y * outWidth * CHANNELS]
        );
    }

    rgba   = std::move(trimmed);
    width  = outWidth;
    height = outHeight;
}


std::vector<float> io::decodeSRGB(const std::vector<uint16_t>& rgba)
{
    constexpr float MAX_VALUE = (float)std::numeric_limits<uint16_t>::max();

    // One entry per 16 bit value
    std::vector<float> table((size_t)std::numeric_limits<uint16_t>::max() + 1);

    for (size_t i = 0; i < table.size(); ++i) {
        table[i] = srgbToLinear((float)i / MAX_VALUE);
    }

    std::vector<float> linear(rgba.size());

    forEachPixel(linear, [&](float* pixel, size_t i) {
        const float alpha = (float)rgba[i + ALPHA] / MAX_VALUE;

        for (size_t c = 0; c < COLORS; ++c) {
            pixel[c] = alpha * table[rgba[i + c]];
        }

        pixel[ALPHA] = alpha;
    });

    return linear;
}


std::vector<uint8_t> io::reduceToSRGB(
    std::vector<float> rgba,
    uint32_t& width, uint32_t& height,
    uint32_t maxWidth, uint32_t maxHeight)
{
    const double scale = std::min({ 1.0, (double)maxWidth / width, (double)maxHeight / height });

    const uint32_t outWidth  = std::max((uint32_t)std::lround(width * scale), 1u);
    const uint32_t outHeight = std::max((uint32_t)std::lround(height * scale), 1u);

    resizeAndEncode(rgba, width, height, outWidth, outHeight);

    width  = outWidth;
    height = outHeight;

    return quantize<uint8_t>(rgba);
}


void io::exportImage(
    const std::filesystem::path& filepath,
    std::vector<float> rgba,
    uint32_t width, uint32_t height,
    const ExportOptions& options)
{
    if (options.trim) {
        trimTransparentBorders(rgba, width, height);
    }

    uint32_t outWidth  = width;
    uint32_t outHeight = height;

    fitLongEdge(outWidth, outHeight, options.longEdge);

    resizeAndEncode(rgba, width, height, outWidth, outHeight);

    const float amount = sharpeningAmount(options.sharpening);

    if (amount > 0.0f) {
        sharpen(rgba, outWidth, outHeight, amount);
    }

    const bool transparent = !isOpaque(rgba) && supportsTransparency(filepath);

    if (!transparent) {
        // Over white, blended as the image editors do.
        for (size_t i = 0; i < rgba.size(); i += CHANNELS) {
            const float alpha = rgba[i + ALPHA];

            for (size_t c = 0; c < COLORS; ++c) {
                rgba[i + c] = alpha * rgba[i + c] + (1.0f - alpha);
            }
        }

        rgba = dropAlpha(rgba);
    }

    const uint32_t channels = transparent ? (uint32_t)CHANNELS : (uint32_t)COLORS;

    const std::string ext = lowercaseExtension(filepath);
    const bool supports16Bits = (ext == ".png" || ext == ".tiff" || ext == ".tif");

    if (options.bitDepth == 16 && supports16Bits) {
        Image::save_image_ldr(filepath, quantize<uint16_t>(rgba), outWidth, outHeight, channels);
    }
    else {
        Image::save_image_ldr(filepath, quantize<uint8_t>(rgba), outWidth, outHeight, channels, options.jpegQuality);
    }
}
