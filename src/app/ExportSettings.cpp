#include <app/ExportSettings.h>
#include <app/Translation.h>
#include <app/Widgets.h>

#include <io/FileName.h>
#include <io/Image.h>
#include <io/Parallel.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>


namespace {

// Resamples (bilinear) an interleaved image through the crop / rotate
// geometry. width and height are updated to the output size.
std::vector<float> applyCrop(
    const std::vector<float>& src,
    unsigned int& width,
    unsigned int& height,
    unsigned int channels,
    const ImageViewer::CropGeometry& crop)
{
    if (crop.isIdentity() ||
        crop.imageWidth != (float)width ||
        crop.imageHeight != (float)height) {
        return src;
    }

    const unsigned int outWidth  = crop.outputWidth();
    const unsigned int outHeight = crop.outputHeight();

    std::vector<float> dst((size_t)outWidth * outHeight * channels);

    auto fetch = [&](int x, int y, unsigned int c) {
        x = std::clamp(x, 0, (int)width - 1);
        y = std::clamp(y, 0, (int)height - 1);
        return src[((size_t)y * width + x) * channels + c];
    };

    io::parallelFor(outHeight, [&](size_t begin, size_t end) {
        for (unsigned int y = (unsigned int)begin; y < (unsigned int)end; ++y) {
            for (unsigned int x = 0; x < outWidth; ++x) {
                const ImVec2 p = crop.outputToImage(x, y);

                const float fx = p.x - 0.5f;
                const float fy = p.y - 0.5f;
                const int x0 = (int)std::floor(fx);
                const int y0 = (int)std::floor(fy);
                const float tx = fx - (float)x0;
                const float ty = fy - (float)y0;

                for (unsigned int c = 0; c < channels; ++c) {
                    const float top    = fetch(x0, y0,     c) * (1.0f - tx) + fetch(x0 + 1, y0,     c) * tx;
                    const float bottom = fetch(x0, y0 + 1, c) * (1.0f - tx) + fetch(x0 + 1, y0 + 1, c) * tx;

                    dst[((size_t)y * outWidth + x) * channels + c] = top * (1.0f - ty) + bottom * ty;
                }
            }
        }
    });

    width  = outWidth;
    height = outHeight;

    return dst;
}


// Crops a rendered image, in place, and writes it.
void writeImage(
    const std::filesystem::path& filepath,
    RenderedImage& image,
    const ImageViewer::CropGeometry& crop,
    const ExportSettings& settings)
{
    unsigned int width  = image.width;
    unsigned int height = image.height;

    if (!image.ldr.empty()) {
        io::ExportOptions options = settings.options;
        options.longEdge = settings.outputLongEdge();

        const std::vector<float> rgba = applyCrop(io::decodeSRGB(image.ldr), width, height, 4, crop);

        io::exportImage(filepath, rgba, width, height, options);
    }
    else {
        // The depth follows the same crop / rotation as the color. Without a
        // source depth, no depth layer is written.
        if (!image.z.empty()) {
            unsigned int widthZ  = width;
            unsigned int heightZ = height;

            image.z = applyCrop(image.z, widthZ, heightZ, 1, crop);
        }

        io::premultiplyAlpha(image.hdr);
        image.hdr = applyCrop(image.hdr, width, height, 4, crop);

        const std::string ext = io::lowercaseExtension(filepath);

        // The colors of the EXR files are multiplied by their alpha, unlike the
        // ones of the TIFF files.
        if (ext == ".exr") {
            io::Image::save_exr(filepath, image.hdr, image.z, width, height);
        }
        else if (ext == ".tiff" || ext == ".tif") {
            io::unpremultiplyAlpha(image.hdr);
            io::Image::save_tiff(filepath, image.hdr, image.z, width, height);
        }
        else {
            throw std::runtime_error("Unsupported file extension for HDR export.");
        }
    }
}

} // namespace


std::string ExportSettings::extension() const
{
    const std::string pattern = fileFilter().pattern;

    return "." + pattern.substr(0, pattern.find(';'));
}


std::filesystem::path ExportSettings::withExtension(std::filesystem::path filepath) const
{
    const std::string ext = io::lowercaseExtension(filepath);
    const std::string pattern = fileFilter().pattern;

    if (ext.size() < 2 || (";" + pattern + ";").find(";" + ext.substr(1) + ";") == std::string::npos) {
        filepath += extension();
    }

    return filepath;
}


void ExportSettings::controls(bool transparent)
{
    // Width of the rows, in a popup which fits its content.
    ImGui::Dummy(ImVec2(24.0f * ImGui::GetFontSize(), 0.0f));

    comboRow(trLabel("Format"), &format, "JPEG\0PNG\0TIFF\0OpenEXR\0BMP\0TGA\0");

    if (format == JPEG) {
        sliderWithDefault(trLabel("Quality"), &options.jpegQuality, io::ExportOptions().jpegQuality, 1, 100);
    }
    else if (format == PNG || format == TIFF) {
        const bool isTiff = format == TIFF;
        int depthIndex = hdr() ? 2 : (options.bitDepth == 16) ? 1 : 0;

        if (comboRow(trLabel("Bit Depth"), &depthIndex, trItems(isTiff ? "8 bits\00016 bits\00032 bits float (HDR)\0" : "8 bits\00016 bits\0"))) {
            if (isTiff) {
                tiffFloat = (depthIndex == 2);
            }

            if (depthIndex < 2) {
                options.bitDepth = (depthIndex == 1) ? 16 : 8;
            }
        }
    }

    const bool isHDR = hdr();

    if (isHDR) {
        ImGui::TextDisabled("%s", tr("Linear HDR image, without tone mapping"));
    }

    if (transparent && !hasTransparency()) {
        ImGui::TextDisabled("%s", tr("No transparency in this format: white background"));
    }

    // The HDR files are meant to be edited further: always full size.
    ImGui::BeginDisabled(isHDR);

    if (transparent) {
        checkboxRow(trLabel("Crop to the Subject"), &options.trim);
    }

    checkboxRow(trLabel("Resize"), &resize);

    ImGui::BeginDisabled(!resize);

    rowLabel(trLabel("Long Edge"));

    if (ImGui::InputInt("##LongEdge", &longEdge, 10, 100)) {
        longEdge = std::clamp(longEdge, 16, 32768);
    }

    ImGui::EndDisabled();

    int sharpening = (int)options.sharpening;

    if (comboRow(trLabel("Sharpening"), &sharpening, trItems("Off\0Low\0Standard\0High\0"))) {
        options.sharpening = (io::OutputSharpening)sharpening;
    }

    ImGui::EndDisabled();
}


std::vector<uint8_t> cropAndReduce(
    const RenderedImage& image,
    const ImageViewer::CropGeometry& crop,
    uint32_t maxWidth, uint32_t maxHeight,
    uint32_t& width, uint32_t& height)
{
    width  = image.width;
    height = image.height;

    std::vector<float> rgba = applyCrop(io::decodeSRGB(image.ldr), width, height, 4, crop);

    return io::reduceToSRGB(std::move(rgba), width, height, maxWidth, maxHeight);
}


void writeExport(
    const std::filesystem::path& filepath,
    RenderedImage image,
    const ImageViewer::CropGeometry& crop,
    const ExportSettings& settings,
    const io::ImageMetadata& metadata)
{
    io::replaceFile(filepath, [&](const std::filesystem::path& temporaryPath) {
        writeImage(temporaryPath, image, crop, settings);
        io::embedMetadata(temporaryPath, metadata);
    });
}
