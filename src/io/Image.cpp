#include <io/Image.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include <tiffio.h>
#include <tinyexr.h>
#include <zlib.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBIW_WINDOWS_UTF8
#include <stb_image_write.h>


using namespace io;


namespace {

// Private TIFF tag (in the range free to use) and EXR attribute holding the
// settings of the image. Unlike a standard description tag, other programs
// drop them when they save an image they modified.
constexpr uint32_t TiffTagSettings = 65210;
constexpr const char* ExrAttributeSettings = "edScreenshotStudioSettings";


// Declares the private tags to libtiff, for every file it opens.
void registerTiffTags(TIFF* tif)
{
    static const TIFFFieldInfo fields[] = {
        {
            TiffTagSettings, TIFF_VARIABLE, TIFF_VARIABLE, TIFF_ASCII,
            FIELD_CUSTOM, 1, 0, const_cast<char*>("EDScreenshotStudioSettings")
        }
    };

    TIFFMergeFieldInfo(tif, fields, 1);
}


// Opens a TIFF file, with Unicode path support on Windows.
TIFF* openTiff(const std::filesystem::path& filepath, const char* mode)
{
    static const TIFFExtendProc previousExtender = TIFFSetTagExtender(registerTiffTags);
    (void)previousExtender;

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


// Reduces an image, given row by row, to a sRGB encoded RGBA one. Each pixel is
// the average of the clipped colors it covers, as when the image is displayed
// reduced.
class ThumbnailBuilder
{
public:
    ThumbnailBuilder(uint32_t srcWidth, uint32_t srcHeight, uint32_t maxWidth, uint32_t maxHeight)
        : _srcWidth(srcWidth), _srcHeight(srcHeight)
    {
        const double scale = std::min({ 1.0, (double)maxWidth / srcWidth, (double)maxHeight / srcHeight });

        _width  = std::max(1u, (uint32_t)std::lround(srcWidth * scale));
        _height = std::max(1u, (uint32_t)std::lround(srcHeight * scale));

        _sum.resize((size_t)_width * 3);
        _pixels.resize((size_t)_width * _height * 4);
    }

    uint32_t width() const { return _width; }
    uint32_t height() const { return _height; }

    // Source rows covered by a row of the thumbnail.
    uint32_t firstRow(uint32_t y) const { return (uint32_t)((uint64_t)y * _srcHeight / _height); }

    void addRow(const float* row, size_t samplesPerPixel)
    {
        for (uint32_t x = 0; x < _width; x++) {
            const uint32_t begin = (uint32_t)((uint64_t)x * _srcWidth / _width);
            const uint32_t end   = (uint32_t)((uint64_t)(x + 1) * _srcWidth / _width);

            for (size_t c = 0; c < 3; c++) {
                float sum = 0.0f;

                for (uint32_t srcX = begin; srcX < end; srcX++) {
                    // In this order, an invalid value (NaN) gives 0.
                    sum += std::min(std::max(0.0f, row[srcX * samplesPerPixel + c]), 1.0f);
                }

                _sum[3 * x + c] += sum / (float)(end - begin);
            }
        }

        ++_rowCount;
    }

    // Writes a row of the thumbnail from the source rows added since the last
    // one.
    void endRow(uint32_t y)
    {
        for (uint32_t x = 0; x < _width; x++) {
            uint8_t* pixel = &_pixels[((size_t)y * _width + x) * 4];

            for (size_t c = 0; c < 3; c++) {
                const float linear = _sum[3 * x + c] / (float)std::max(_rowCount, 1u);
                const float encoded = (linear <= 0.0031308f) ? 12.92f * linear : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;

                pixel[c] = (uint8_t)std::lround(encoded * 255.0f);
            }

            pixel[3] = 255;
        }

        std::fill(_sum.begin(), _sum.end(), 0.0f);
        _rowCount = 0;
    }

    std::vector<uint8_t> takePixels() { return std::move(_pixels); }

private:
    uint32_t _srcWidth;
    uint32_t _srcHeight;
    uint32_t _width;
    uint32_t _height;

    std::vector<float> _sum;
    uint32_t _rowCount = 0;

    std::vector<uint8_t> _pixels;
};


// Builds the thumbnail of the first directory of a TIFF file. The captures have
// a strip per row: a few rows are enough for each one of the thumbnail, the
// others are not even read. Returns false when the file cannot be read.
bool readTiffThumbnail(TIFF* tif, ThumbnailBuilder& thumbnail, uint32_t srcHeight, size_t samplesPerPixel)
{
    constexpr uint32_t MAX_ROWS = 4;

    const tmsize_t rowSize = TIFFScanlineSize(tif);

    std::vector<uint8_t> strip((size_t)TIFFStripSize(tif));
    uint32_t loadedStrip = UINT32_MAX;

    uint32_t rowsPerStrip = srcHeight;
    TIFFGetFieldDefaulted(tif, TIFFTAG_ROWSPERSTRIP, &rowsPerStrip);
    rowsPerStrip = std::clamp(rowsPerStrip, 1u, srcHeight);

    for (uint32_t y = 0; y < thumbnail.height(); y++) {
        const uint32_t begin = thumbnail.firstRow(y);
        const uint32_t rows  = thumbnail.firstRow(y + 1) - begin;
        const uint32_t count = std::min(rows, MAX_ROWS);

        for (uint32_t i = 0; i < count; i++) {
            const uint32_t row = begin + i * rows / count;
            const uint32_t iStrip = row / rowsPerStrip;

            if (iStrip != loadedStrip) {
                if (TIFFReadEncodedStrip(tif, iStrip, strip.data(), (tmsize_t)strip.size()) < 0) {
                    return false;
                }

                loadedStrip = iStrip;
            }

            thumbnail.addRow(reinterpret_cast<const float*>(&strip[(size_t)(row % rowsPerStrip) * rowSize]), samplesPerPixel);
        }

        thumbnail.endRow(y);
    }

    return true;
}


// Writes a sRGB encoded, 8 or 16 bit RGB or RGBA image in TIFF format.
void saveTiffLDR(
    const std::filesystem::path& filepath,
    const void* pixels,
    uint32_t width, uint32_t height,
    uint32_t channels,
    uint16_t bitsPerSample)
{
    TIFF* tif = openTiff(filepath, "w");

    if (!tif) {
        throw std::runtime_error("Failed to open TIFF file for writing: " + filepath.u8string());
    }

    TIFFSetField(tif, TIFFTAG_IMAGEWIDTH, width);
    TIFFSetField(tif, TIFFTAG_IMAGELENGTH, height);
    TIFFSetField(tif, TIFFTAG_SAMPLESPERPIXEL, channels);
    TIFFSetField(tif, TIFFTAG_BITSPERSAMPLE, bitsPerSample);
    TIFFSetField(tif, TIFFTAG_SAMPLEFORMAT, SAMPLEFORMAT_UINT);
    TIFFSetField(tif, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB);
    TIFFSetField(tif, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(tif, TIFFTAG_COMPRESSION, COMPRESSION_ADOBE_DEFLATE);
    TIFFSetField(tif, TIFFTAG_PREDICTOR, PREDICTOR_HORIZONTAL);
    TIFFSetField(tif, TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(tif, 0));

    if (channels == 4) {
        const uint16_t extraSamples[1] = { EXTRASAMPLE_UNASSALPHA };
        TIFFSetField(tif, TIFFTAG_EXTRASAMPLES, 1, extraSamples);
    }

    const size_t rowSize = (size_t)width * channels * (bitsPerSample / 8);

    // TIFFWriteScanline() may modify the row it is given (predictor).
    std::vector<uint8_t> row(rowSize);

    bool success = true;

    for (uint32_t y = 0; y < height && success; y++) {
        std::memcpy(row.data(), static_cast<const uint8_t*>(pixels) + y * rowSize, rowSize);
        success = TIFFWriteScanline(tif, row.data(), y, 0) >= 0;
    }

    success = success && TIFFFlush(tif);

    TIFFClose(tif);

    if (!success) {
        throw std::runtime_error("Failed to write TIFF file: " + filepath.u8string());
    }
}


void appendBigEndian(std::vector<uint8_t>& data, uint32_t value)
{
    for (int shift = 24; shift >= 0; shift -= 8) {
        data.push_back((uint8_t)(value >> shift));
    }
}


void writePngChunk(std::ofstream& file, const char* type, const std::vector<uint8_t>& data)
{
    std::vector<uint8_t> chunk;
    chunk.reserve(data.size() + 12);

    appendBigEndian(chunk, (uint32_t)data.size());
    chunk.insert(chunk.end(), type, type + 4);
    chunk.insert(chunk.end(), data.begin(), data.end());

    // The checksum covers the type and the data.
    appendBigEndian(chunk, (uint32_t)crc32(0, chunk.data() + 4, (uInt)(data.size() + 4)));

    file.write(reinterpret_cast<const char*>(chunk.data()), chunk.size());
}


// Paeth predictor of the PNG format, from the bytes on the left, above and
// above left.
uint8_t paethPredictor(int left, int above, int aboveLeft)
{
    const int p = left + above - aboveLeft;
    const int distLeft      = std::abs(p - left);
    const int distAbove     = std::abs(p - above);
    const int distAboveLeft = std::abs(p - aboveLeft);

    if (distLeft <= distAbove && distLeft <= distAboveLeft) {
        return (uint8_t)left;
    }

    return (uint8_t)((distAbove <= distAboveLeft) ? above : aboveLeft);
}


// Writes a sRGB encoded, 16 bit RGB or RGBA image in PNG format: stb only writes 8 bit
// ones.
void savePng16(
    const std::filesystem::path& filepath,
    const std::vector<uint16_t>& pixels,
    uint32_t width, uint32_t height,
    uint32_t channels)
{
    constexpr uint8_t FILTER_PAETH = 4;

    const size_t pixelSize = channels * sizeof(uint16_t);
    const size_t valuesPerRow = (size_t)width * channels;
    const size_t rowSize = (size_t)width * pixelSize;

    // Rows of big endian values, each one after its filter type.
    std::vector<uint8_t> filtered;
    filtered.reserve((rowSize + 1) * height);

    std::vector<uint8_t> previous(rowSize, 0);
    std::vector<uint8_t> current(rowSize);

    for (uint32_t y = 0; y < height; y++) {
        const uint16_t* row = &pixels[y * valuesPerRow];

        for (size_t i = 0; i < valuesPerRow; i++) {
            current[2 * i + 0] = (uint8_t)(row[i] >> 8);
            current[2 * i + 1] = (uint8_t)(row[i] & 0xff);
        }

        filtered.push_back(FILTER_PAETH);

        for (size_t i = 0; i < rowSize; i++) {
            const uint8_t left      = (i >= pixelSize) ? current[i - pixelSize] : 0;
            const uint8_t aboveLeft = (i >= pixelSize) ? previous[i - pixelSize] : 0;

            filtered.push_back((uint8_t)(current[i] - paethPredictor(left, previous[i], aboveLeft)));
        }

        previous.swap(current);
    }

    uLongf compressedSize = compressBound((uLong)filtered.size());
    std::vector<uint8_t> compressed(compressedSize);

    if (compress2(compressed.data(), &compressedSize, filtered.data(), (uLong)filtered.size(), Z_DEFAULT_COMPRESSION) != Z_OK) {
        throw std::runtime_error("Failed to compress PNG file: " + filepath.u8string());
    }

    compressed.resize(compressedSize);

    std::vector<uint8_t> header;
    appendBigEndian(header, width);
    appendBigEndian(header, height);
    header.push_back(16);   // Bits per channel
    header.push_back((channels == 4) ? 6 : 2);  // Color type: RGBA or RGB
    header.push_back(0);    // Compression method: deflate
    header.push_back(0);    // Filter method: adaptive
    header.push_back(0);    // Not interlaced

    std::ofstream file(filepath, std::ios::binary);

    const uint8_t signature[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
    file.write(reinterpret_cast<const char*>(signature), sizeof(signature));

    writePngChunk(file, "IHDR", header);
    writePngChunk(file, "sRGB", { 0 });     // Perceptual rendering intent
    writePngChunk(file, "IDAT", compressed);
    writePngChunk(file, "IEND", {});

    file.close();

    if (!file) {
        throw std::runtime_error("Failed to write PNG file: " + filepath.u8string());
    }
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
    uint32_t width, uint32_t height,
    const std::string& settings)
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
    TIFFSetField(tif, TIFFTAG_PREDICTOR, PREDICTOR_FLOATINGPOINT);
    TIFFSetField(tif, TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(tif, 0));

    if (!settings.empty()) {
        TIFFSetField(tif, TiffTagSettings, settings.c_str());
    }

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

    // The predictor works in place in the buffer it is given: write a copy of
    // each row.
    std::vector<float> scanline;

    const auto writeScanline = [&](const float* row, size_t nValues, uint32_t y) {
        scanline.assign(row, row + nValues);

        if (TIFFWriteScanline(tif, scanline.data(), y, 0) < 0) {
            throwWriteError();
        }
    };

    for (uint32_t y = 0; y < height; y++) {
        writeScanline(&rgb[static_cast<size_t>(y) * width * 4], static_cast<size_t>(width) * 4, y);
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
        TIFFSetField(tif, TIFFTAG_PREDICTOR, PREDICTOR_FLOATINGPOINT);
        TIFFSetField(tif, TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(tif, 0));
        TIFFSetField(tif, TIFFTAG_SUBFILETYPE, FILETYPE_PAGE);
        TIFFSetField(tif, TIFFTAG_PAGENUMBER, 1, 2);
        TIFFSetField(tif, TIFFTAG_PAGENAME, "ZBuffer");

        for (uint32_t y = 0; y < height; y++) {
            writeScanline(&z[static_cast<size_t>(y) * width], width, y);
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
    uint32_t width, uint32_t height,
    const std::string& settings)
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
        header.requested_pixel_types[i] = settings.empty() ? TINYEXR_PIXELTYPE_HALF : TINYEXR_PIXELTYPE_FLOAT;
    }

    if (hasZBuffer) {
        // Keep depth at full float precision.
        header.pixel_types[4]           = TINYEXR_PIXELTYPE_FLOAT;
        header.requested_pixel_types[4] = TINYEXR_PIXELTYPE_FLOAT;
    }

    EXRAttribute settingsAttribute = {};

    if (!settings.empty()) {
        strcpy(settingsAttribute.name, ExrAttributeSettings);
        strcpy(settingsAttribute.type, "string");
        settingsAttribute.value = reinterpret_cast<unsigned char*>(const_cast<char*>(settings.data()));
        settingsAttribute.size = static_cast<int>(settings.size());

        header.custom_attributes = &settingsAttribute;
        header.num_custom_attributes = 1;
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


std::string Image::load_settings(const std::filesystem::path& filepath)
{
    const std::string ext = lowercaseExtension(filepath);
    std::string settings;

    if (ext == ".tiff" || ext == ".tif") {
        if (TIFF* tif = openTiff(filepath, "r")) {
            const char* value = nullptr;

            if (TIFFGetField(tif, TiffTagSettings, &value) && value) {
                settings = value;
            }

            TIFFClose(tif);
        }
    }
    else if (ext == ".exr") {
        const std::string filename = filepath.u8string();

        EXRVersion version;
        EXRHeader header;
        InitEXRHeader(&header);

        const char* err = nullptr;

        if (ParseEXRVersionFromFile(&version, filename.c_str()) != TINYEXR_SUCCESS || version.multipart) {
            return settings;
        }

        if (ParseEXRHeaderFromFile(&header, &version, filename.c_str(), &err) != TINYEXR_SUCCESS) {
            FreeEXRErrorMessage(err);
            return settings;
        }

        for (int i = 0; i < header.num_custom_attributes; i++) {
            const EXRAttribute& attribute = header.custom_attributes[i];

            if (strcmp(attribute.name, ExrAttributeSettings) == 0) {
                settings.assign(reinterpret_cast<const char*>(attribute.value), attribute.size);
            }
        }

        FreeEXRHeader(&header);
    }

    return settings;
}


void Image::load_thumbnail(
    const std::filesystem::path& filepath,
    uint32_t maxWidth, uint32_t maxHeight,
    std::vector<uint8_t>& rgba,
    uint32_t& width, uint32_t& height,
    bool& hasSettings)
{
    if (lowercaseExtension(filepath) == ".exr") {
        std::vector<float> rgb;
        std::vector<float> z;
        uint32_t srcWidth, srcHeight;
        bool hasZBuffer;

        load_exr(filepath, rgb, z, srcWidth, srcHeight, hasZBuffer);

        ThumbnailBuilder thumbnail(srcWidth, srcHeight, maxWidth, maxHeight);

        for (uint32_t y = 0; y < thumbnail.height(); y++) {
            for (uint32_t row = thumbnail.firstRow(y); row < thumbnail.firstRow(y + 1); row++) {
                thumbnail.addRow(&rgb[(size_t)row * srcWidth * 3], 3);
            }

            thumbnail.endRow(y);
        }

        width  = thumbnail.width();
        height = thumbnail.height();
        rgba   = thumbnail.takePixels();
        hasSettings = !load_settings(filepath).empty();
        return;
    }

    const std::unique_ptr<TIFF, decltype(&TIFFClose)> tif(openTiff(filepath, "r"), TIFFClose);

    if (!tif) {
        throw std::runtime_error("Failed to open TIFF file: " + filepath.u8string());
    }

    uint32_t srcWidth = 0;
    uint32_t srcHeight = 0;
    uint16_t samplesPerPixel = 1;
    const char* settings = nullptr;

    TIFFGetField(tif.get(), TIFFTAG_IMAGEWIDTH, &srcWidth);
    TIFFGetField(tif.get(), TIFFTAG_IMAGELENGTH, &srcHeight);
    TIFFGetFieldDefaulted(tif.get(), TIFFTAG_SAMPLESPERPIXEL, &samplesPerPixel);

    if (!isFloatTiffDirectory(tif.get()) || TIFFIsTiled(tif.get()) || samplesPerPixel < 3 || srcWidth == 0 || srcHeight == 0) {
        throw std::runtime_error("Unsupported TIFF format, 32 bit float RGB expected: " + filepath.u8string());
    }

    hasSettings = TIFFGetField(tif.get(), TiffTagSettings, &settings) && settings;

    ThumbnailBuilder thumbnail(srcWidth, srcHeight, maxWidth, maxHeight);

    if (!readTiffThumbnail(tif.get(), thumbnail, srcHeight, samplesPerPixel)) {
        throw std::runtime_error("Failed to read TIFF file: " + filepath.u8string());
    }

    width  = thumbnail.width();
    height = thumbnail.height();
    rgba   = thumbnail.takePixels();
}


void Image::save_image_ldr(
    const std::filesystem::path& filepath,
    const std::vector<uint8_t>& pixels,
    uint32_t width, uint32_t height,
    uint32_t channels,
    int jpegQuality)
{
    // stb expects UTF-8 file names (STBIW_WINDOWS_UTF8)
    const std::string filename = filepath.u8string();
    const std::string ext = lowercaseExtension(filepath);

    if (ext == ".tiff" || ext == ".tif") {
        saveTiffLDR(filepath, pixels.data(), width, height, channels, 8);
        return;
    }

    int ret = 0;

    if (ext == ".png") {
        ret = stbi_write_png(filename.c_str(), width, height, channels, pixels.data(), channels * sizeof(uint8_t) * width);
    }
    else if (ext == ".jpg" || ext == ".jpeg") {
        ret = stbi_write_jpg(filename.c_str(), width, height, channels, pixels.data(), jpegQuality);
    }
    else if (ext == ".bmp") {
        ret = stbi_write_bmp(filename.c_str(), width, height, channels, pixels.data());
    }
    else if (ext == ".tga") {
        ret = stbi_write_tga(filename.c_str(), width, height, channels, pixels.data());
    }

    if (ret == 0) {
        throw std::runtime_error("Failed to save image: " + filename);
    }
}


void Image::save_image_ldr(
    const std::filesystem::path& filepath,
    const std::vector<uint16_t>& pixels,
    uint32_t width, uint32_t height,
    uint32_t channels)
{
    const std::string ext = lowercaseExtension(filepath);

    if (ext == ".png") {
        savePng16(filepath, pixels, width, height, channels);
    }
    else if (ext == ".tiff" || ext == ".tif") {
        saveTiffLDR(filepath, pixels.data(), width, height, channels, 16);
    }
    else {
        throw std::runtime_error("Unsupported 16 bit image format: " + filepath.u8string());
    }
}
