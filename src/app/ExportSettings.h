#pragma once

#include <app/ImageViewer.h>

#include <io/ImageExport.h>
#include <io/Metadata.h>

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>


// Format and options of the exported files, for an image or a batch.
struct ExportSettings
{
    enum Format : int
    {
        JPEG = 0,
        PNG,
        TIFF,
        OpenEXR,
        BMP,
        TGA,
        FormatCount
    };

    int format = JPEG;
    bool tiffFloat = false;
    bool resize = false;
    int longEdge = 1920;
    io::ExportOptions options;

    // True when the export is a linear HDR image, with the ZBuffer if any,
    // instead of an image as displayed.
    bool hdr() const { return format == OpenEXR || (format == TIFF && tiffFloat); }

    // True when the format stores the transparency of a cutout.
    bool hasTransparency() const { return format == PNG || format == TIFF || format == OpenEXR; }

    // Longest side of the exported images, 0 for the original size.
    uint32_t outputLongEdge() const { return (resize && !hdr()) ? (uint32_t)longEdge : 0; }

    const SDL_DialogFileFilter& fileFilter() const { return FileFilters[format]; }

    // Default extension of the format, with the dot.
    std::string extension() const;

    // Adds the default extension, unless the file already has one of the
    // format: the extension decides of the format of the file.
    std::filesystem::path withExtension(std::filesystem::path filepath) const;

    // Renders the widgets editing these settings. transparent tells if the
    // image to export is a cutout with a transparent background.
    void controls(bool transparent = false);

    // Indexed by Format.
    static constexpr SDL_DialogFileFilter FileFilters[FormatCount] = {
        { "JPEG", "jpg;jpeg" },
        { "PNG", "png" },
        { "TIFF", "tiff;tif" },
        { "OpenEXR", "exr" },
        { "BMP", "bmp" },
        { "Truevision TGA", "tga" }
    };
};


// Image rendered with its settings, before the crop.
struct RenderedImage
{
    uint32_t width = 0;
    uint32_t height = 0;

    // RGBA pixels: sRGB encoded, or linear for the HDR exports.
    std::vector<uint16_t> ldr;
    std::vector<float> hdr;

    // Original ZBuffer for the HDR exports, empty without one.
    std::vector<float> z;
};

// Crops a rendered image, not a HDR one, and reduces it to fit in the given
// size. width and height receive the size of the result, whose RGBA pixels are
// sRGB encoded.
std::vector<uint8_t> cropAndReduce(
    const RenderedImage& image,
    const ImageViewer::CropGeometry& crop,
    uint32_t maxWidth, uint32_t maxHeight,
    uint32_t& width, uint32_t& height
);

// Crops a rendered image and writes it. The format depends on the extension of
// the file and on the kind of image which was rendered. Throws an exception on
// failure.
void writeExport(
    const std::filesystem::path& filepath,
    RenderedImage image,
    const ImageViewer::CropGeometry& crop,
    const ExportSettings& settings,
    const io::ImageMetadata& metadata
);
