#include <io/Image.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <cstdlib>
#include <stdexcept>
#include <string>

#include <tiffio.h>
#include <tinyexr.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBIW_WINDOWS_UTF8
#include <stb_image_write.h>


using namespace io;


namespace {

// Opens a TIFF file, with Unicode path support on Windows.
TIFF* openTiff(const std::filesystem::path& filepath, const char* mode)
{
#ifdef _WIN32
    return TIFFOpenW(filepath.c_str(), mode);
#else
    return TIFFOpen(filepath.c_str(), mode);
#endif
}


// Only 32 bit float interleaved images are supported (as written by
// ED Screenshot and by this program).
bool isFloatTiffDirectory(TIFF* tif)
{
    uint16_t bitsPerSample = 0;
    uint16_t sampleFormat = SAMPLEFORMAT_UINT;
    uint16_t planarConfig = PLANARCONFIG_CONTIG;

    TIFFGetFieldDefaulted(tif, TIFFTAG_BITSPERSAMPLE, &bitsPerSample);
    TIFFGetFieldDefaulted(tif, TIFFTAG_SAMPLEFORMAT, &sampleFormat);
    TIFFGetFieldDefaulted(tif, TIFFTAG_PLANARCONFIG, &planarConfig);

    return bitsPerSample == 32
        && sampleFormat == SAMPLEFORMAT_IEEEFP
        && planarConfig == PLANARCONFIG_CONTIG;
}

} // namespace


std::string io::lowercaseExtension(const std::filesystem::path& filepath)
{
    std::string ext = filepath.extension().u8string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });

    return ext;
}


void Image::load_tiff(
    const std::filesystem::path& filepath,
    std::vector<float>& rgb,
    std::vector<float>& z,
    uint32_t& width, uint32_t& height,
    bool& hasZBuffer)
{
    rgb.clear();
    z.clear();
    width = 0;
    height = 0;
    hasZBuffer = false;

    TIFF* tif = openTiff(filepath, "r");

    if (!tif) {
        throw std::runtime_error("Failed to open TIFF file: " + filepath.u8string());
    }

    bool firstDirectory = true;

    do {
        uint32_t dirWidth = 0;
        uint32_t dirHeight = 0;
        uint16_t samplesPerPixel = 1;

        TIFFGetField(tif, TIFFTAG_IMAGEWIDTH, &dirWidth);
        TIFFGetField(tif, TIFFTAG_IMAGELENGTH, &dirHeight);
        TIFFGetFieldDefaulted(tif, TIFFTAG_SAMPLESPERPIXEL, &samplesPerPixel);

        const tmsize_t scanlineSize = TIFFScanlineSize(tif);

        if (firstDirectory) {
            if (!isFloatTiffDirectory(tif) || samplesPerPixel < 3 || dirWidth == 0 || dirHeight == 0) {
                TIFFClose(tif);
                throw std::runtime_error("Unsupported TIFF format, 32 bit float RGB expected: " + filepath.u8string());
            }

            // First directory holds the interleaved RGB color image.
            width = dirWidth;
            height = dirHeight;
            rgb.resize(static_cast<size_t>(dirWidth) * dirHeight * 3);

            std::vector<uint8_t> scanline(scanlineSize);

            for (uint32_t y = 0; y < dirHeight; y++) {
                if (TIFFReadScanline(tif, scanline.data(), y, 0) < 0) {
                    TIFFClose(tif);
                    throw std::runtime_error("Failed to read TIFF file: " + filepath.u8string());
                }

                const float* src =
                    reinterpret_cast<const float*>(scanline.data());
                float* dst = &rgb[static_cast<size_t>(y) * dirWidth * 3];

                for (uint32_t x = 0; x < dirWidth; x++) {
                    dst[3 * x + 0] = src[samplesPerPixel * x + 0];
                    dst[3 * x + 1] = src[samplesPerPixel * x + 1];
                    dst[3 * x + 2] = src[samplesPerPixel * x + 2];
                }
            }

            firstDirectory = false;
        }
        else {
            // Subsequent directory holds the single-channel depth image. It is
            // optional: ignore it when it does not match the color image.
            if (!isFloatTiffDirectory(tif) || dirWidth != width || dirHeight != height) {
                break;
            }

            z.resize(static_cast<size_t>(dirWidth) * dirHeight);

            std::vector<uint8_t> scanline(scanlineSize);

            for (uint32_t y = 0; y < dirHeight; y++) {
                if (TIFFReadScanline(tif, scanline.data(), y, 0) < 0) {
                    z.clear();
                    break;
                }

                const float* src =
                    reinterpret_cast<const float*>(scanline.data());
                float* dst = &z[static_cast<size_t>(y) * dirWidth];

                for (uint32_t x = 0; x < dirWidth; x++) {
                    dst[x] = src[samplesPerPixel * x];
                }
            }

            break;
        }
    } while (TIFFReadDirectory(tif));

    TIFFClose(tif);

    hasZBuffer = !z.empty();
}


void Image::save_tiff(
    const std::filesystem::path& filepath,
    const std::vector<float>& rgb,
    const std::vector<float>& z,
    uint32_t width, uint32_t height)
{
    TIFF* tif = openTiff(filepath, "w");

    if (!tif) {
        throw std::runtime_error("Failed to open TIFF file for writing: " + filepath.u8string());
    }

    const bool hasZBuffer = !z.empty();
    
    uint16_t extraSamples[1] = { EXTRASAMPLE_UNASSALPHA };

    TIFFSetField(tif, TIFFTAG_IMAGEWIDTH, width);
    TIFFSetField(tif, TIFFTAG_IMAGELENGTH, height);
    TIFFSetField(tif, TIFFTAG_SAMPLESPERPIXEL, 4);
    TIFFSetField(tif, TIFFTAG_BITSPERSAMPLE, 32);
    TIFFSetField(tif, TIFFTAG_SAMPLEFORMAT, SAMPLEFORMAT_IEEEFP);
    TIFFSetField(tif, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB);
    TIFFSetField(tif, TIFFTAG_EXTRASAMPLES, 1, extraSamples);
    TIFFSetField(tif, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(tif, TIFFTAG_COMPRESSION, COMPRESSION_ADOBE_DEFLATE);
    TIFFSetField(tif, TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(tif, 0));

    if (hasZBuffer) {
        // Mark the color image as the first page of a multi-page document so
        // the depth layer can be appended as an additional directory below.
        TIFFSetField(tif, TIFFTAG_SUBFILETYPE, FILETYPE_PAGE);
        TIFFSetField(tif, TIFFTAG_PAGENUMBER, 0, 2);
    }

    // A failed write (e.g. a full disk) must not go unnoticed: the file would
    // be truncated.
    const auto throwWriteError = [&]() {
        TIFFClose(tif);
        throw std::runtime_error("Failed to write TIFF file: " + filepath.u8string());
    };

    for (uint32_t y = 0; y < height; y++) {
        const float* row = &rgb[static_cast<size_t>(y) * width * 4];

        if (TIFFWriteScanline(tif, const_cast<float*>(row), y, 0) < 0) {
            throwWriteError();
        }
    }

    if (hasZBuffer) {
        // Append the depth buffer as a second directory. Readers that only
        // look at the first page ignore it, keeping the file compatible with
        // common software.
        if (!TIFFWriteDirectory(tif)) {
            throwWriteError();
        }

        TIFFSetField(tif, TIFFTAG_IMAGEWIDTH, width);
        TIFFSetField(tif, TIFFTAG_IMAGELENGTH, height);
        TIFFSetField(tif, TIFFTAG_SAMPLESPERPIXEL, 1);
        TIFFSetField(tif, TIFFTAG_BITSPERSAMPLE, 32);
        TIFFSetField(tif, TIFFTAG_SAMPLEFORMAT, SAMPLEFORMAT_IEEEFP);
        TIFFSetField(tif, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_MINISBLACK);
        TIFFSetField(tif, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
        TIFFSetField(tif, TIFFTAG_COMPRESSION, COMPRESSION_ADOBE_DEFLATE);
        TIFFSetField(tif, TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(tif, 0));
        TIFFSetField(tif, TIFFTAG_SUBFILETYPE, FILETYPE_PAGE);
        TIFFSetField(tif, TIFFTAG_PAGENUMBER, 1, 2);
        TIFFSetField(tif, TIFFTAG_PAGENAME, "ZBuffer");

        for (uint32_t y = 0; y < height; y++) {
            const float* row = &z[static_cast<size_t>(y) * width];

            if (TIFFWriteScanline(tif, const_cast<float*>(row), y, 0) < 0) {
                throwWriteError();
            }
        }
    }

    // Writes the last directory
    if (!TIFFFlush(tif)) {
        throwWriteError();
    }

    TIFFClose(tif);
}


void Image::load_exr(
    const std::filesystem::path& filepath,
    std::vector<float>& rgb,
    std::vector<float>& z,
    uint32_t& width, uint32_t& height,
    bool& hasZBuffer)
{
    rgb.clear();
    z.clear();
    width = 0;
    height = 0;
    hasZBuffer = false;

    // tinyexr expects UTF-8 file names
    const std::string filename = filepath.u8string();

    EXRVersion version;
    if (ParseEXRVersionFromFile(&version, filename.c_str()) != TINYEXR_SUCCESS) {
        throw std::runtime_error("Not a valid EXR file: " + filename);
    }

    if (version.multipart || version.tiled) {
        throw std::runtime_error("Unsupported EXR format, single part scanline image expected: " + filename);
    }

    EXRHeader header;
    InitEXRHeader(&header);

    const char* err = nullptr;
    if (ParseEXRHeaderFromFile(&header, &version, filename.c_str(), &err)
        != TINYEXR_SUCCESS) {
		std::string errorMessage;

        if (err) {
            errorMessage = err;
            FreeEXRErrorMessage(err);
        }

		throw std::runtime_error("Failed to parse EXR header: " + errorMessage);
    }

    // Read everything back as full float.
    for (int i = 0; i < header.num_channels; i++) {
        header.requested_pixel_types[i] = TINYEXR_PIXELTYPE_FLOAT;
    }

    EXRImage image;
    InitEXRImage(&image);

    if (LoadEXRImageFromFile(&image, &header, filename.c_str(), &err)
        != TINYEXR_SUCCESS) {
		std::string errorMessage;

        if (err) {
			errorMessage = err;
            FreeEXRErrorMessage(err);
        }
        FreeEXRHeader(&header);

		throw std::runtime_error("Failed to load EXR image: " + errorMessage);
    }

    width = static_cast<uint32_t>(image.width);
    height = static_cast<uint32_t>(image.height);

    int channelR = -1;
    int channelG = -1;
    int channelB = -1;
    int channelZ = -1;

    for (int i = 0; i < header.num_channels; i++) {
        const char* name = header.channels[i].name;

        if (strcmp(name, "R") == 0) {
            channelR = i;
        }
        else if (strcmp(name, "G") == 0) {
            channelG = i;
        }
        else if (strcmp(name, "B") == 0) {
            channelB = i;
        }
        else if (strcmp(name, "Z") == 0) {
            channelZ = i;
        }
    }

    const size_t numPixels = static_cast<size_t>(width) * height;

    rgb.resize(numPixels * 3);

    const float* srcR = channelR >= 0
        ? reinterpret_cast<const float*>(image.images[channelR]) : nullptr;
    const float* srcG = channelG >= 0
        ? reinterpret_cast<const float*>(image.images[channelG]) : nullptr;
    const float* srcB = channelB >= 0
        ? reinterpret_cast<const float*>(image.images[channelB]) : nullptr;

    for (size_t iPx = 0; iPx < numPixels; iPx++) {
        rgb[3 * iPx + 0] = srcR ? srcR[iPx] : 0.0f;
        rgb[3 * iPx + 1] = srcG ? srcG[iPx] : 0.0f;
        rgb[3 * iPx + 2] = srcB ? srcB[iPx] : 0.0f;
    }

    if (channelZ >= 0) {
        const float* srcZ =
            reinterpret_cast<const float*>(image.images[channelZ]);

        z.resize(numPixels);

        for (size_t iPx = 0; iPx < numPixels; iPx++) {
            z[iPx] = srcZ[iPx];
        }
    }

    FreeEXRImage(&image);
    FreeEXRHeader(&header);

    hasZBuffer = channelZ >= 0;
}


void Image::save_exr(
    const std::filesystem::path& filepath,
    const std::vector<float>& rgb,
    const std::vector<float>& z,
    uint32_t width, uint32_t height)
{
    const bool hasZBuffer = !z.empty();
    const int numChannels = hasZBuffer ? 5 : 4;

    EXRHeader header;
    InitEXRHeader(&header);

    EXRImage image;
    InitEXRImage(&image);

    image.num_channels = numChannels;
    image.width = static_cast<int>(width);
    image.height = static_cast<int>(height);

    const size_t numPixels = static_cast<size_t>(width) * height;

    // De-interleave into planar channels.
    std::vector<float> planes[4];

    for (size_t iImage = 0; iImage < 4; iImage++) {
        planes[iImage].resize(numPixels);

        for (size_t iPx = 0; iPx < numPixels; iPx++) {
            planes[iImage][iPx] = rgb[4 * iPx + iImage];
        }
    }

    // EXR requires channels sorted alphabetically: B, G, R, Z
    float* image_ptr[5];
    image_ptr[0] = planes[3].data(); // A
    image_ptr[1] = planes[2].data(); // B
    image_ptr[2] = planes[1].data(); // G
    image_ptr[3] = planes[0].data(); // R

    if (hasZBuffer) {
        image_ptr[4] = const_cast<float*>(z.data()); // Z
    }

    image.images = reinterpret_cast<unsigned char**>(image_ptr);

    header.num_channels = numChannels;

    // Lossless: much smaller files than uncompressed ones.
    header.compression_type = TINYEXR_COMPRESSIONTYPE_ZIP;

    header.channels =
        static_cast<EXRChannelInfo*>(
            malloc(sizeof(EXRChannelInfo) * numChannels));

    strcpy(header.channels[0].name, "A");
    strcpy(header.channels[1].name, "B");
    strcpy(header.channels[2].name, "G");
    strcpy(header.channels[3].name, "R");

    if (hasZBuffer) {
        strcpy(header.channels[4].name, "Z");
    }

    header.pixel_types =
        static_cast<int*>(malloc(sizeof(int) * numChannels));

    header.requested_pixel_types =
        static_cast<int*>(malloc(sizeof(int) * numChannels));

    for (int i = 0; i < 4; i++) {
        header.pixel_types[i]           = TINYEXR_PIXELTYPE_FLOAT;
        header.requested_pixel_types[i] = TINYEXR_PIXELTYPE_HALF;
    }

    if (hasZBuffer) {
        // Keep depth at full float precision.
        header.pixel_types[4]           = TINYEXR_PIXELTYPE_FLOAT;
        header.requested_pixel_types[4] = TINYEXR_PIXELTYPE_FLOAT;
    }

    const char* err = nullptr;

    int ret = SaveEXRImageToFile(
        &image,
        &header,
        filepath.u8string().c_str(),    // tinyexr expects UTF-8 file names
        &err);

    free(header.channels);
    free(header.pixel_types);
    free(header.requested_pixel_types);

    if (ret != TINYEXR_SUCCESS) {
		std::string errorMessage;

        if (err) {
			errorMessage = err;
            FreeEXRErrorMessage(err);
        }

        throw std::runtime_error("Failed to save EXR image: " + filepath.u8string() + " Error: " + errorMessage);
    }
}


void Image::save_image_ldr(
    const std::filesystem::path& filepath,
    const std::vector<uint8_t>& rgb,
    uint32_t width, uint32_t height)
{
    // stb expects UTF-8 file names (STBIW_WINDOWS_UTF8)
    const std::string filename = filepath.u8string();
    const std::string ext = lowercaseExtension(filepath);

    int ret = 0;

    if (ext == ".png") {
        ret = stbi_write_png(filename.c_str(), width, height, 4, rgb.data(), 4 * sizeof(uint8_t) * width);
    }
    else if (ext == ".jpg" || ext == ".jpeg") {
        ret = stbi_write_jpg(filename.c_str(), width, height, 4, rgb.data(), 90);
    }
    else if (ext == ".bmp") {
        ret = stbi_write_bmp(filename.c_str(), width, height, 4, rgb.data());
    }
    else if (ext == ".tga") {
        ret = stbi_write_tga(filename.c_str(), width, height, 4, rgb.data());
    }

    if (ret == 0) {
        throw std::runtime_error("Failed to save image: " + filename);
    }
}